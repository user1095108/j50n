#ifndef J50N_HPP
# define J50N_HPP
# pragma once

#include <algorithm> // std::find_if()
#include <array>
#include <bit>
#include <charconv> // std::from_chars()
#include <climits> // CHAR_BIT
#include <compare> // std::partial_ordering
#include <cstddef> // std::size_t
#include <cstdint> // std::uintmax_t
#include <cstring> // std::memcpy()
#include <ostream> // operator<<()
#include <string>
#include <string_view>
#include <tuple> // std::ignore
#include <type_traits>
#include <utility> // std::forward()

#if __has_include(<simd>) && defined(__cpp_lib_simd)
# include <simd>
#endif

#if defined(__GNUC__) && defined(__SSE__)
# include <immintrin.h>
#elif defined(__GNUC__) && defined(__ARM_NEON)
# include <arm_neon_sve_bridge.h>
#elif defined(__GNUC__) && defined(__riscv_vector)
# include <riscv_vector.h>
#elif defined(__GNUC__) && defined(__wasm_simd128__)
# include <wasm_simd128.h>
#endif

namespace j50n_::detail
{

[[nodiscard]] constexpr unsigned char operator""_uc(
  unsigned long long const c) noexcept
{
  return c;
}

}

class j50n
{
  std::string_view s_;

  struct S
  {
    using size_type = std::string_view::size_type;
    using uchar = unsigned char;

    template <std::size_t N>
    struct fixed_string
    {
      struct { char const data[N > 1u ? N - 1 : 1]; } const value;

      consteval fixed_string(char const(&s)[N]) noexcept :
        value{[&]<auto ...I>(std::index_sequence<I...>) noexcept
          {
            return decltype(value){s[I]...};
          }(std::make_index_sequence<N - 1>())}
      {
      }

      [[nodiscard]] constexpr operator std::string_view() const noexcept
      {
        return {value.data, N - 1};
      }
    };

    template <fixed_string... Strings>
    [[nodiscard]] static constexpr bool any_of(
      std::string_view const sv) noexcept
    {
      return ((Strings == sv) || ...);
    }

    template <unsigned char ...Char>
    [[nodiscard]] static constexpr bool any_of(unsigned char const v) noexcept
    {
      return ((Char == v) || ...);
    }

    template <fixed_string... Strings>
    [[nodiscard]] static constexpr std::size_t index_of(
      std::string_view const sv) noexcept
    {
      std::size_t ndx{};
      return std::ignore = ((sv == Strings || !++ndx) || ...), ndx;
    }

    template <uchar lo, uchar hi>
    [[nodiscard]] static constexpr bool range(uchar const c) noexcept
    {
      static_assert(lo <= hi, "range bounds must be ordered");
      return lo <= c && c <= hi;
    }

    [[nodiscard]] static constexpr bool is_hex(char const c) noexcept
    {
      using namespace j50n_::detail;
      return range<'0', '9'>(c) || range<'a', 'f'>(c | 0x20_uc);
    }

    [[nodiscard]] static constexpr auto hex4(auto p) noexcept
    {
      unsigned v{};
      for (auto const end(p + 4); end != p; ++p)
        if (v <<= 4; S::range<'0', '9'>(*p)) v |= *p - '0';
        else if (char const c(*p | 0x20);
          S::range<'a', 'f'>(c)) v |= c - 'a' + 10;
        else return std::pair(v, false);
      return std::pair(v, true);
    }

    #include "barestr.hpp"

    static void each_item(std::string_view const s, auto cb) noexcept
    {
      using namespace j50n_::detail;

      char const *start, *end(s.data() + s.size());
      unsigned depth{};

      for (auto i(s.data()); end != i; ++i)
        // any_of<' ', ':', ',', '\n', '\t', '\r'>(c))
        if (auto const c{uchar(*i)};
          c < 59_uc && (uchar(0x0400100100002600ull >> c) & 1_uc))
          continue;
        else if ('{' == (c | 0x20_uc))         // '[' or '{'
        {
          if (2u == ++depth) start = i;
        }
        else if ('}' == (c | 0x20_uc))         // ']' or '}'
        {
          if (depth && (1u == --depth))
          {
            if (c - *start != 2_uc || cb(start, i, true)) break;
          }
          else if (!depth) break;
        }
        else
        { // delimit token
          auto const quot('"' == c);
          auto const e(quot ? str_end(i + 1, end) :
            ('-' == c || range<'0', '9'>(c) || range<'a', 'z'>(c | 0x20_uc) ?
              bare_end(i, end) : nullptr));

          if (!e || (1u == depth && cb(i, e, quot)) || end == e)
            break;

          i = e - !quot;
        }
    }

    [[nodiscard]] static std::string_view find(std::string_view const s,
      std::string_view const key) noexcept
    {
      if (s.empty() || '{' != s.front()) return {};

      std::string_view val;

      each_item(s,
        [&, expecting_key = false, key_found = false](auto const p,
          auto const e, bool const incl) mutable noexcept -> bool
        {
          if ((expecting_key = !expecting_key))
          {
            if (auto const quoted('"' == *p); expecting_key &&
              std::string_view(p + quoted, size_type(e - p) - quoted) == key)
              key_found = true;
          }
          else if (key_found)
            return val = {p, size_type(e - p) + incl}, true;

          return false;
        }
      );

      return val;
    }

    [[nodiscard]] static std::string_view find(std::string_view const s,
      std::size_t index) noexcept
    {
      if (s.empty() || '[' != s.front()) return {};

      std::string_view val;

      each_item(s,
        [&](auto const p, auto const e, bool const incl) noexcept -> bool
        {
          return index ? --index, false :
            (val = {p, size_type(e - p) + incl}, true);
        }
      );

      return val;
    }

    template <typename F>
    static consteval bool feach_noexcept() noexcept
    {
      if constexpr(requires(F f){f(std::declval<j50n>(),
        std::declval<std::size_t>());})
        return noexcept(std::declval<F&>()(std::declval<j50n>(),
          std::declval<std::size_t>()));
      else if constexpr(requires(F f){f(std::declval<j50n>());})
        return noexcept(std::declval<F&>()(std::declval<j50n>()));
      else
        return noexcept(std::declval<F&>()(std::declval<std::string_view>(),
          std::declval<j50n>()));
    }

    static void trim(std::string_view& s) noexcept
    {
      auto const p(s.find_first_not_of(" \t\n\r"));
      s = std::string_view::npos == p ? std::string_view{} :
        s.substr(p, size_type(s.find_last_not_of(" \t\n\r") - p) + 1);
    }
  };

  explicit j50n(int, auto&& ...a)
    noexcept(noexcept(decltype(s_)(std::forward<decltype(a)>(a)...)))
    requires std::is_constructible_v<decltype(s_), decltype(a)&&...>:
    s_(std::forward<decltype(a)>(a)...)
  {
  }

public:
  j50n() = default;

  j50n(j50n const&) = default;
  j50n(j50n&&) = default;

  template <std::size_t N>
  explicit j50n(char const(&a)[N]) noexcept: j50n(a, N - 1) { }

  explicit j50n(auto&& ...a)
    noexcept(noexcept(decltype(s_)(std::forward<decltype(a)>(a)...)))
    requires(std::is_constructible_v<decltype(s_), decltype(a)&&...> &&
      ((!std::is_same_v<std::remove_cvref_t<decltype(a)>, std::nullptr_t>) && ...)):
    s_(std::forward<decltype(a)>(a)...)
  {
    S::trim(s_);
  }

  //
  j50n& operator=(j50n const&) = default;
  j50n& operator=(j50n&&) = default;

  template <std::size_t N>
  j50n& operator=(char const(&a)[N]) noexcept
  {
    return operator=(std::string_view(a, N - 1));
  }

  j50n& operator=(auto&& a)
    noexcept(noexcept(
      S::trim(s_ = std::string_view(std::forward<decltype(a)>(a)))))
    requires(std::is_constructible_v<decltype(s_), decltype(a)&&> &&
      !std::is_same_v<std::remove_cvref_t<decltype(a)>, std::nullptr_t>)
  {
    S::trim(s_ = std::string_view(std::forward<decltype(a)>(a)));

    return *this;
  }

  //
  [[nodiscard]] bool operator==(j50n const o) const noexcept
  {
    return s_ == o.s_;
  }

  [[nodiscard]] bool operator==(std::nullptr_t) const noexcept
  {
    return is_null();
  }

  [[nodiscard]] bool operator==(auto const a) const noexcept
    requires std::is_arithmetic_v<decltype(a)>
  {
    return *this <=> a == 0;
  }

  [[nodiscard]] std::partial_ordering operator<=>(auto const a) const noexcept
    requires(std::is_arithmetic_v<decltype(a)>)
  {
    if (auto const [x, err](get<decltype(a)>()); !err)
      return x <=> a;

    if constexpr(!std::is_same_v<bool, std::remove_cv_t<decltype(a)>>)
      if (auto const [x, err](get<double>()); !err)
        return x <=> double(a);

    return std::partial_ordering::unordered;
  }

  template <std::size_t N>
  [[nodiscard]] bool operator==(char const(&a)[N]) const
    noexcept(noexcept(operator==(std::string_view(a, N - 1))))
  {
    return operator==(std::string_view(a, N - 1));
  }

  [[nodiscard]] bool operator==(std::string_view const v) const
  {
    if (!is_string()) return false;

    auto const sv(get());
    return v == (std::string_view::npos == sv.find('\\') ? sv : unescape(sv));
  }

  [[nodiscard]] explicit operator bool() const noexcept
  {
    return !(is_empty() || is_null());
  }

  //
  template <std::size_t N>
  [[nodiscard]] j50n operator[](char const(&a)[N]) const noexcept
  {
    return j50n({}, S::find(s_, std::string_view(a, N - 1)));
  }

  [[nodiscard]] j50n operator[](auto&& a) const noexcept
  {
    return j50n({}, S::find(s_, std::forward<decltype(a)>(a)));
  }

  //
  [[nodiscard]] bool is_array() const noexcept
  {
    return !s_.empty() && ('[' == s_.front());
  }

  [[nodiscard]] bool is_bare() const noexcept
  {
    return !s_.empty() && !S::any_of<'[', '{', '"'>(s_.front());
  }

  [[nodiscard]] bool is_bool() const noexcept
  {
    return S::any_of<"true", "false">(s_);
  }

  [[nodiscard]] bool is_container() const noexcept
  {
    return is_array() || is_object();
  }

  [[nodiscard]] bool is_empty() const noexcept
  {
    return s_.empty();
  }

  [[nodiscard]] bool is_empty_array() const noexcept
  {
    return is_array() && !size();
  }

  [[nodiscard]] bool is_empty_object() const noexcept
  {
    return is_object() && !size();
  }

  [[nodiscard]] bool is_empty_string() const noexcept
  {
    return S::any_of<"\"\"">(s_);
  }

  [[nodiscard]] bool is_false() const noexcept
  {
    return S::any_of<"false">(s_);
  }

  [[nodiscard]] bool is_integer() const noexcept
  {
    return !get<std::intmax_t>().second;
  }

  [[nodiscard]] bool is_unsigned() const noexcept
  {
    return !get<std::uintmax_t>().second;
  }

  [[nodiscard]] bool is_null() const noexcept
  {
    return S::any_of<"null">(s_);
  }

  [[nodiscard]] bool is_number() const noexcept
  {
    return !get<double>().second;
  }

  [[nodiscard]] bool is_object() const noexcept
  {
    return !s_.empty() && ('{' == s_.front());
  }

  [[nodiscard]] bool is_string() const noexcept
  {
    return !s_.empty() && ('"' == s_.front());
  }

  [[nodiscard]] bool is_true() const noexcept
  {
    return S::any_of<"true">(s_);
  }

  //
  [[nodiscard]] std::string_view data() const noexcept { return s_; }

  [[nodiscard]] j50n const& view() const noexcept { return *this; }

  [[nodiscard]] j50n view(auto&& a, auto&& ...b) const noexcept
  {
    auto r((*this)[std::forward<decltype(a)>(a)]);

    return ((r = r[std::forward<decltype(b)>(b)]), ...), r;
  }

  [[nodiscard]] bool contains(auto&& ...a) const noexcept
    requires(!!sizeof...(a))
  {
    return !view(std::forward<decltype(a)>(a)...).is_empty();
  }

  [[nodiscard]] std::string_view get() const noexcept
  {
    if (!is_string()) return s_;

    auto const sz(s_.size());
    return {s_.data() + 1, sz - 1 - (sz >= 2u && '"' == s_.back())};
  }

  template <int = 0>
  [[nodiscard]] std::string_view get(auto&& ...a) const noexcept
  {
    return view(std::forward<decltype(a)>(a)...).get();
  }

  template <std::size_t N>
  [[nodiscard]] std::string_view get_or(char const (&a)[N],
    auto&& ...b) const noexcept
  {
    auto const v(view(std::forward<decltype(b)>(b)...));

    return v.is_empty() ? std::string_view(a, N - 1) : v.get();
  }

  [[nodiscard]] std::string_view get_or(std::string_view const a,
    auto&& ...b) const noexcept
  {
    auto const v(view(std::forward<decltype(b)>(b)...));

    return v.is_empty() ? a : v.get();
  }

  template <typename U>
  [[nodiscard]] std::pair<std::remove_cv_t<U>, bool> get(
    auto&& ...a) const noexcept
    requires(std::is_arithmetic_v<U> &&
      !std::is_same_v<bool, std::remove_cv_t<U>>)
  {
    auto const sv(view(std::forward<decltype(a)>(a)...).s_);

    std::remove_cv_t<U> r{}; auto const end(sv.data() + sv.size());
    auto const [ptr, ec](std::from_chars(sv.data(), end, r));
    return std::pair(r, std::errc{} != ec || end != ptr);
  }

  template <typename U>
  [[nodiscard]] std::pair<bool, bool> get(auto&& ...a) const noexcept
    requires std::is_same_v<bool, std::remove_cv_t<U>>
  {
    auto const ndx(S::index_of<"true", "false">(
      view(std::forward<decltype(a)>(a)...).s_));
    return {!ndx, 2u == ndx};
  }

  template <typename U>
  [[nodiscard]] std::remove_cv_t<U> get_or(U const a,
    auto&& ...b) const noexcept
    requires std::is_arithmetic_v<U>
  {
    auto const [v, err](get<U>(std::forward<decltype(b)>(b)...));

    return err ? a : v;
  }

  [[nodiscard]] static std::string unescape(auto&& sv)
  {
    return S::unescape(std::forward<decltype(sv)>(sv));
  }

  //
  [[nodiscard]] std::size_t size() const noexcept
  {
    std::size_t sz{};

    feach([&](j50n) noexcept { ++sz; });
    feach([&](std::string_view, j50n) noexcept { ++sz; });

    return sz;
  }

  //
  void feach(auto f) const
    noexcept(S::feach_noexcept<decltype(f)>())
    requires(
      requires{f(std::declval<j50n>(), std::declval<std::size_t>());} ||
      requires{f(std::declval<j50n>());} ||
      requires{f(std::declval<std::string_view>(), std::declval<j50n>());}
    )
  {
    if constexpr(requires{f(std::declval<j50n>(),
      std::declval<std::size_t>());} || requires{f(std::declval<j50n>());})
    { // element-style callable: arrays only
      if (is_array())
        S::each_item(s_,
          [&, i = std::size_t{}](auto const p, auto const e,
            bool const incl) mutable
            noexcept(S::feach_noexcept<decltype(f)>()) -> bool
            {
              j50n const item({}, p, S::size_type(e - p) + incl);
              if constexpr(requires{bool(f(item, i));}) return f(item, i++);
              else if constexpr(requires{bool(f(item));}) { return f(item); }
              else if constexpr(requires{f(item);}) { f(item); return false; }
              else { f(item, i++); return false; }
            }
        );
    }
    else if constexpr(requires{f(std::declval<std::string_view>(),
      std::declval<j50n>());})
    { // key/value callable: objects only
      if (is_object())
        S::each_item(s_,
          [&, expecting_key = false, key = std::string_view()](
            auto const p, auto const e, bool const incl) mutable
            noexcept(S::feach_noexcept<decltype(f)>()) -> bool
            {
              if ((expecting_key = !expecting_key))
              {
                bool const quoted('"' == *p);
                key = {p + quoted, S::size_type(e - p) - quoted};

                return false;
              }

              j50n const val({}, p, S::size_type(e - p) + incl);

              if constexpr(requires{bool(f(key, val));}) return f(key, val);
              else { f(key, val); return false; }
            }
        );
    }
  }
};

//////////////////////////////////////////////////////////////////////////////
inline std::ostream& operator<<(std::ostream& os, j50n const j)
{
  return os << j.get();
}

#endif // J50N_HPP
