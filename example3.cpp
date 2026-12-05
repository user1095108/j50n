// example3.cpp — practical examples of reading JSON with j50n.hpp
//
// j50n is a lightweight, read-only JSON view for C++20. It does not own the
// input: keep the source string alive and unchanged for as long as its views
// are used. Navigation is lazy; strings are returned as raw slices unless
// explicitly decoded with j50n::unescape().
//
// Build: g++ -std=c++20 -O2 -Wall -Wextra -pedantic example3.cpp -o example3

#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>

#include "j50n.hpp"

int main()
{
    using std::cout;
    cout << std::boolalpha;

    // 1. The input buffer owns the JSON. j50n itself only stores a view.
    // A string literal also works, but this example uses std::string to make
    // the ownership/lifetime relationship explicit.
    std::string const json = R"json(
    {
        "name": "Milestone X200",
        "version": 2,
        "enabled": true,
        "rating": 4.75,
        "owner": null,
        "locale": "en-GB",
        "tags": ["iot", "sensor", "ultra-low-power"],
        "server": {
            "host": "10.0.0.7",
            "port": 8080,
            "tls": false
        },
        "sensors": [
            {"id": "s1", "temp": 21.5, "online": true},
            {"id": "s2", "temp": 19.8, "online": false},
            {"id": "s3", "temp": 23.1, "online": true}
        ],
        "greeting": "H\u00e9llo, \"w\u00f6rld\"\n",
        "empty_array": [],
        "empty_object": {},
        "empty_string": ""
    }
    )json";

    j50n const doc{std::string_view{json}};

    // 2. Navigate with operator[], view(), and get().
    // Each result is another non-owning j50n view into the same JSON buffer.
    cout << "Name: " << doc["name"] << '\n';
    cout << "Second sensor: " << doc["sensors"][1]["id"] << '\n';
    cout << "Server port: " << doc.view("server", "port") << '\n';
    cout << "First sensor ID: " << doc.get("sensors", 0, "id") << '\n';

    // contains() checks whether the complete path resolves to a value.
    cout << "Has server TLS setting: " << doc.contains("server", "tls") << '\n';
    cout << "Has server username: " << doc.contains("server", "user") << '\n';

    // A missing path produces an empty view. Chaining from it is safe.
    j50n const missing = doc["does_not_exist"]["still_missing"];
    cout << "Missing view is empty: " << missing.is_empty() << "\n\n";

    // 3. Typed reads.
    // get<T>() returns {value, error}; check error before using the value.
    auto const [port, port_error] = doc.get<int>("server", "port");
    auto const [version, version_error] = doc.get<int>("version");
    auto const [rating, rating_error] = doc.get<double>("rating");
    auto const [enabled, enabled_error] = doc.get<bool>("enabled");

    if (!port_error && !version_error && !rating_error && !enabled_error)
        cout << "Typed values: port=" << port
             << ", version=" << version
             << ", rating=" << rating
             << ", enabled=" << enabled << '\n';

    // A failed conversion is reported; the returned value is value-initialized.
    auto const [bad_port, bad_port_error] = doc.get<int>("server", "host");
    cout << "Reading host as int failed: " << bad_port_error
         << " (value=" << bad_port << ")\n";

    // get_or() provides a fallback when a path is missing or conversion fails.
    cout << "Locale: " << doc.get_or("en-US", "locale") << '\n';
    cout << "Missing locale fallback: " << doc.get_or("en-US", "language") << '\n';
    cout << "Timeout fallback: " << doc.get_or(1500, "server", "timeout_ms") << '\n';

    // null is present, not missing: get_or() therefore returns the raw "null".
    cout << "Owner value: " << doc.get_or("anonymous", "owner") << '\n';
    cout << "Owner is null: " << (doc["owner"] == nullptr) << "\n\n";

    // 4. Presence, null, and truthiness are different concepts.
    // operator bool() tests only whether a view is non-empty and non-null.
    // It does NOT evaluate a JSON boolean or treat 0/empty containers as false.
    cout << "enabled is JSON true: " << doc["enabled"].is_true() << '\n';
    cout << "enabled is JSON true: " << (doc["enabled"] == true) << '\n';
    cout << "enabled is JSON true: " << doc["enabled"].get<bool>().first << '\n';
    cout << "TLS is JSON false: " << doc["server"]["tls"].is_false() << '\n';
    cout << "Missing view converts to bool: " << bool(missing) << '\n';
    cout << "Null converts to bool: " << bool(doc["owner"]) << '\n';
    cout << "Empty array converts to bool: " << bool(doc["empty_array"]) << '\n';
    cout << "Zero-like values should be tested by type/value, not operator bool.\n";

    // Use get<bool>() or is_true()/is_false() for JSON booleans.
    auto const [tls, tls_error] = doc.get<bool>("server", "tls");
    if (!tls_error)
        cout << "TLS enabled: " << tls << '\n';

    // Comparisons preserve JSON types: a number is not the string "2".
    cout << "Port equals 8080: " << (doc["server"]["port"] == 8080) << '\n';
    cout << "Rating > 4.5: " << (doc["rating"] > 4.5) << '\n';
    cout << "Name matches: " << (doc["name"] == "Milestone X200") << '\n';
    cout << "Version is string \"2\": " << (doc["version"] == "2") << "\n\n";

    // 5. Iterate over objects and arrays with feach().
    // Object callback: (key, value). Array callback: (item) or (item, index).
    cout << "Server settings:\n";
    doc["server"].feach([](std::string_view key, j50n value)
    {
        cout << "  " << key << " = " << value << '\n';
    });

    cout << "Tags:\n";
    doc["tags"].feach([](j50n tag, std::size_t index)
    {
        cout << "  [" << index << "] " << tag << '\n';
    });

    // A bool-returning callback stops iteration when it returns true.
    // Do not use `if (sensor["online"])`: operator bool() is not the JSON
    // boolean value test. is_true() (or get<bool>()) is the right check.
    cout << "First offline sensor: ";
    doc["sensors"].feach([](j50n sensor)
    {
        if (sensor["online"].is_true())
            return false; // online; continue

        cout << sensor["id"] << '\n';
        return true;      // found it; stop
    });

    // A small aggregation using typed reads from each array element.
    double temperature_sum = 0.0;
    std::size_t temperature_count = 0;

    doc["sensors"].feach([&](j50n sensor)
    {
        auto const [temperature, error] = sensor.get<double>("temp");
        if (!error)
        {
            temperature_sum += temperature;
            ++temperature_count;
        }
    });

    if (temperature_count != 0)
        cout << "Average temperature: "
             << temperature_sum / temperature_count << " C across "
             << temperature_count << " sensors\n\n";

    // 6. Sizes and type inspection.
    cout << "Top-level members: " << doc.size() << '\n';
    cout << "Sensors: " << doc["sensors"].size() << '\n';
    cout << "Tags: " << doc["tags"].size() << '\n';

    cout << "name is string: " << doc["name"].is_string() << '\n';
    cout << "version is number: " << doc["version"].is_number() << '\n';
    cout << "enabled is bool: " << doc["enabled"].is_bool() << '\n';
    cout << "owner is null: " << doc["owner"].is_null() << '\n';
    cout << "tags is array: " << doc["tags"].is_array() << '\n';
    cout << "server is object: " << doc["server"].is_object() << '\n';
    cout << "empty array: " << doc["empty_array"].is_empty_array() << '\n';
    cout << "empty object: " << doc["empty_object"].is_empty_object() << '\n';
    cout << "empty string: " << doc["empty_string"].is_empty_string() << "\n\n";

    // 7. String access: raw JSON contents versus decoded UTF-8.
    // get() returns the contents between the quotes, retaining JSON escapes.
    std::string_view const raw_greeting = doc["greeting"].get();
    cout << "Raw string contents: " << raw_greeting << '\n';

    // unescape() allocates a std::string and decodes escapes, including \uXXXX.
    std::string const greeting = j50n::unescape(raw_greeting);
    cout << "Decoded string: " << greeting << '\n';

    // String comparison decodes escaped content automatically.
    cout << "Decoded comparison matches: "
         << (doc["greeting"] == "Héllo, \"wörld\"\n") << "\n\n";

    // 8. A sub-view is independently navigable, but still borrows the input.
    j50n const second_sensor = doc["sensors"][1];
    cout << "Second sensor JSON: " << second_sensor << '\n';
    cout << "Second sensor: " << second_sensor["id"]
         << " @ " << second_sensor["temp"] << " C\n";

    // Keep `json` alive and unchanged until all j50n views are no longer used.
    return 0;
}
