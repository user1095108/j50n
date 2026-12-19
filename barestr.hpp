#if defined(__GNUC__) && (defined(__AVX2__) || defined(__SSE2__))
  #if defined(__AVX2__)
  using vector_type = unsigned char __attribute__ ((vector_size (32)));
  #else
  using vector_type = unsigned char __attribute__ ((vector_size (16)));
  #endif // __AVX2__

  template <unsigned char Char>
  [[nodiscard]] static vector_type splat() noexcept
  {
    return vector_type{} + Char;
  }

  [[nodiscard]] static unsigned movemask(auto const v) noexcept
  {
#if defined(__AVX2__)
    return unsigned(_mm256_movemask_epi8(_mm256_loadu_si256(
      reinterpret_cast<__m256i const*>(&v))));
#elif defined(__SSE2__)
    return unsigned(_mm_movemask_epi8(_mm_loadu_si128(
      reinterpret_cast<__m128i const*>(&v))));
#endif
  }

  [[nodiscard]] static auto str_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;;)
    {
      auto const rem(std::size_t(end - i));
      vector_type w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
        w = splat<'!'>(),
        [&rem, q = reinterpret_cast<char*>(&w), p = i]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});

      if (auto const m(movemask((w == splat<'"'>()) | (w == splat<'\\'>()) |
        (w < splat<0x20>()) | (w >= splat<0x80>()))); m)
      {
        auto const lane(unsigned(std::countr_zero(m)));
        i += lane;

        switch (uchar const b(w[lane]); b)
        {
          case '"':
            return i;

          case '\\':
            if (end == ++i) [[unlikely]]
              return decltype(i){};

            // !any_of<'"', '\\', '/', 'b', 'f', 'n', 'r', 't', 'u'>(*i))
            if (auto const u{uchar(*i)}; u != 34_uc && u != 47_uc && // '"'  '/'
              (uchar(u - 92_uc) >= 26_uc ||
              !(uchar(0x03440441u >> (u - 92_uc)) & 1_uc))) // '\\' b f n r t u
              return decltype(i){};

            if ('u' == *i && (end - i < 5 || !is_hex(*++i) || !is_hex(*++i) ||
              !is_hex(*++i) || !is_hex(*++i)))
              return decltype(i){};

            break;

          default: // byte < 0x20 or >= 0x80
            if (!range<0xc2_uc, 0xf4_uc>(b))
              return decltype(i){};

            if (end == ++i || uchar(*i) < (0xE0_uc == b ? 0xA0_uc :
              0xF0_uc == b ? 0x90_uc : 0x80_uc) || uchar(*i) >
              (0xED_uc == b ? 0x9F_uc : 0xF4_uc == b ? 0x8F_uc : 0xBF_uc))
              return decltype(i){};

            if (((b >= 0xE0_uc) &&
              (end == ++i || (*i & 0xC0_uc) != 0x80_uc)) ||
              ((b >= 0xF0_uc) && (end == ++i || (*i & 0xC0_uc) != 0x80_uc)))
              return decltype(i){};
        }

        ++i;
      }
      else if (rem >= sizeof w)
        i += sizeof w;
      else
        return decltype(i){};
    }
  }

  [[nodiscard]] static auto bare_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;;)
    {
      auto const rem(std::size_t(end - i));
      vector_type w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
        w = splat<'!'>(),
        [&rem, q = reinterpret_cast<char*>(&w), p = i]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});

      if (auto const m(movemask((w == splat<':'>()) | (w == splat<','>()) |
        (w == splat<']'>())  | (w == splat<'}'>()) | (w < splat<0x21>()) |
        (w > splat<0x7E>()))); m)
      {
        auto const lane(unsigned(std::countr_zero(m)));
        uchar const b(w[lane]);

        return ((uchar(b - 0x20_uc) <= 0x5E_uc) || // b ∈ [0x20, 0x7E]
          (b < 0x20_uc && uchar(0x2600u >> b) & 1_uc)) ? // b < 0x20 and tab / LF / CR (0x09, 0x0A, 0x0D)
          i + lane : decltype(i){};
      }
      else if (rem >= sizeof w)
        i += sizeof w;
      else
        return end;
    }
  }

  [[nodiscard]] static std::string unescape(std::string_view const sv)
  {
    using namespace j50n_::detail;

    std::string r;
    r.reserve(sv.size());

    auto const hex4 = [](auto p) noexcept -> std::pair<unsigned, bool>
      {
        unsigned v{};
        for (auto const end(p + 4); end != p; ++p)
          if (v <<= 4; S::range<'0', '9'>(*p)) v |= *p - '0';
          else if (char const c(*p | 0x20_uc);
            S::range<'a', 'f'>(c)) v |= c - 'a' + 10;
          else return {{}, false};
        return {v, true};
      };

    auto const end(sv.data() + sv.size());

    for (auto p(sv.data()), p0(p);;)
    {
      auto const rem(std::size_t(end - p));
      vector_type w;

      if (rem >= sizeof w)
        std::memcpy(&w, p, sizeof w);
      else
      {
        w = vector_type{};
        [&rem, q = reinterpret_cast<char*>(&w), p]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});
      }

      if (auto const m(movemask(w == splat<'\\'>())); m)
        p += std::countr_zero(m);
      else if (rem >= sizeof w)
      {
        p += sizeof w;
        continue; // full word, no backslash — keep extending the run
      }
      else
      {
        r.append(p0, end);
        break;
      }

      //assert('\\' == *p);
      r.append(p0, std::size_t(p - p0));

      if (end == ++p) [[unlikely]] // trailing lone backslash
      {
        r += '\\';
        break;
      }

      switch (auto c(*p++); c)
      {
        case 'b': c = '\b'; [[fallthrough]];
        case '"': case '\\': case '/':
        lpsh: r += c; break;
        case 'f': c = '\f'; goto lpsh;
        case 'n': c = '\n'; goto lpsh;
        case 'r': c = '\r'; goto lpsh;
        case 't': c = '\t'; goto lpsh;
        case 'u':
          if (end - p >= 4)
            if (auto const [cp, ok](hex4(p)); ok)
            {
              p += 4;

              auto u(cp);

              if (auto const hi(cp - 0xD800u); hi < 0x800u) // surrogate
              {
                u = 0xFFFDu; // lone surrogate → U+FFFD
                if (hi < 0x400u && end - p >= 6 && *p == '\\' && p[1] == 'u')
                  if (auto const [lo, ok](hex4(p + 2)); ok &&
                    lo - 0xDC00u < 0x400u)
                    u = 0x10000u + (hi << 10u) + (lo - 0xDC00u), p += 6;
              }

              if (u < 0x80u) { c = char(u); goto lpsh; }
              else
                switch (S::uchar const b((u >= 0x800u) + (u >= 0x10000u)); b)
                {
                  char buf[4];
                  case 2:  buf[3] = char(0x80_uc | (u & 0x3F_uc)), u >>= 6;[[fallthrough]];
                  case 1:  buf[2] = char(0x80_uc | (u & 0x3F_uc)), u >>= 6;[[fallthrough]];
                  default: buf[1] = char(0x80_uc | (u & 0x3F_uc));
                           *buf   = char(~0x3Fu >> b | u >> 6);
                           r.append(buf, b + 2u);
                }
              break;
            } [[fallthrough]];
        default:
          r.append(p - 2, 2);
      }

      p0 = p;                   // literal run restarts after the escape
    }

    return r;
  }
#else
  template <typename T> requires(T(-1) > T{} && T(2) > T(1))
  [[nodiscard]] static constexpr T splat(uchar const b) noexcept
  { // 0xbbbb…bb for byte value b
    return T(~T()) / uchar(~uchar()) * T(b);
  }

  template <typename T> requires(T(-1) > T{} && T(2) > T(1))
  [[nodiscard]] static constexpr T has_zero(T const v) noexcept
  { // nonzero iff v contains a zero byte;
    return (v - splat<T>(1)) & T(~v) & T(~splat<T>(uchar(~uchar{}) >> 1));
  }

  template <typename T> requires std::is_trivially_copyable_v<T>
  [[nodiscard]] static constexpr T byteswap(T const value) noexcept
  {
    return []<auto ...I>(auto&& a, std::index_sequence<I...>) noexcept
      {
        return std::bit_cast<T>(std::array{a[sizeof(T) - 1 - I]...});
      }(std::bit_cast<std::array<std::byte const, sizeof(T)>>(value),
        std::make_index_sequence<sizeof(T)>{});
  }

  [[nodiscard]] static auto str_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;;)
    {
      auto const rem(std::size_t(end - i));
      std::uintmax_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
        w = splat<decltype(w)>('!'),
        [&rem, q = reinterpret_cast<char*>(&w), p = i]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});

      if constexpr(std::endian::big == std::endian::native)
        w = byteswap(w);

      if (auto const m(
        has_zero(w ^ splat<decltype(w)>(0x22)) |       // byte == '"'
        has_zero(w ^ splat<decltype(w)>(0x5C)) |       // byte == '\\'
        (((w - splat<decltype(w)>(0x20)) | w) & ~splat<decltype(w)>(0x7f)) // byte < 0x20 or >= 0x80
        ); m)
      {
        unsigned const lane(unsigned(std::countr_zero(m)) / CHAR_BIT);
        i += lane;

        switch (uchar const b(w >> (lane * CHAR_BIT)); b)
        {
          case '"':
            return i;

          case '\\':
            if (end == ++i) [[unlikely]]
              return decltype(i){};

            // !any_of<'"', '\\', '/', 'b', 'f', 'n', 'r', 't', 'u'>(*i))
            if (auto const u{uchar(*i)}; u != 34_uc && u != 47_uc && // '"'  '/'
              (uchar(u - 92_uc) >= 26_uc ||
              !(uchar(0x03440441u >> (u - 92_uc)) & 1_uc))) // '\\' b f n r t u
              return decltype(i){};

            if ('u' == *i && (end - i < 5 || !is_hex(*++i) || !is_hex(*++i) ||
              !is_hex(*++i) || !is_hex(*++i)))
              return decltype(i){};

            break;

          default: // byte < 0x20 or >= 0x80
            if (!range<0xc2_uc, 0xf4_uc>(b))
              return decltype(i){};

            if (end == ++i || uchar(*i) < (0xE0_uc == b ? 0xA0_uc :
              0xF0_uc == b ? 0x90_uc : 0x80_uc) || uchar(*i) >
              (0xED_uc == b ? 0x9F_uc : 0xF4_uc == b ? 0x8F_uc : 0xBF_uc))
              return decltype(i){};

            if (((b >= 0xE0_uc) &&
              (end == ++i || (*i & 0xC0_uc) != 0x80_uc)) ||
              ((b >= 0xF0_uc) && (end == ++i || (*i & 0xC0_uc) != 0x80_uc)))
              return decltype(i){};
        }

        ++i;
      }
      else if (rem >= sizeof w)
        i += sizeof w;
      else
        return decltype(i){};
    }
  }

  static auto bare_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;;)
    {
      auto const rem(std::size_t(end - i));
      std::uintmax_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
        w = splat<decltype(w)>('!'),
        [&rem, q = reinterpret_cast<char*>(&w), p = i]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});

      if constexpr(std::endian::big == std::endian::native)
        w = byteswap(w);

      if (auto const m(
        has_zero(w ^ splat<decltype(w)>(':')) |
        has_zero(w ^ splat<decltype(w)>(',')) |
        has_zero((w ^ splat<decltype(w)>(0x5D)) & ~splat<decltype(w)>(0x20)) | // byte == ']' or '}'
        (((w - splat<decltype(w)>(33)) | (w + splat<decltype(w)>(1)) | w) & // byte < 33 || byte > 126
        ~splat<decltype(w)>(0x7F))); m)
      {
        unsigned const lane(unsigned(std::countr_zero(m)) / CHAR_BIT);
        uchar const b(w >> (lane * CHAR_BIT));

        return ((uchar(b - 0x20_uc) <= 0x5E_uc) || // b ∈ [0x20, 0x7E]
          (b < 0x20_uc && uchar(0x2600u >> b) & 1_uc)) ? // b < 0x20 and tab / LF / CR (0x09, 0x0A, 0x0D)
          i + lane : decltype(i){};
      }
      else if (rem >= sizeof w)
        i += sizeof w;
      else
        return end;
    }
  }

  [[nodiscard]] static std::string unescape(std::string_view const sv)
  {
    using namespace j50n_::detail;

    std::string r;
    r.reserve(sv.size());

    auto const hex4 = [](auto p) noexcept -> std::pair<unsigned, bool>
      {
        unsigned v{};
        for (auto const end(p + 4); end != p; ++p)
          if (v <<= 4; S::range<'0', '9'>(*p)) v |= *p - '0';
          else if (char const c(*p | 0x20_uc);
            S::range<'a', 'f'>(c)) v |= c - 'a' + 10;
          else return {{}, false};
        return {v, true};
      };

    auto const end(sv.data() + sv.size());

    for (auto p(sv.data()), p0(p);;)
    {
      auto const rem(std::size_t(end - p));
      std::uintmax_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, p, sizeof w);
      else
      {
        w = {};
        [&rem, q = reinterpret_cast<char*>(&w), p]<auto... I>(
          std::index_sequence<I...>) mutable noexcept
        {
          (
            (rem & (std::size_t(1) << I) ?
              std::memcpy(q, p, std::size_t(1) << I),
              I != sizeof...(I) - 1 ?
                q += std::size_t(1) << I, p += std::size_t(1) << I :
                nullptr :
             nullptr), ...
          );
        }(std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});
      }

      if constexpr(std::endian::big == std::endian::native)
        w = S::byteswap(w);

      if (auto const m(S::has_zero(w ^ S::splat<decltype(w)>('\\'))); m)
        p += unsigned(std::countr_zero(m)) / CHAR_BIT ;
      else if (rem >= sizeof w)
      {
        p += sizeof w;
        continue; // full word, no backslash — keep extending the run
      }
      else
      {
        r.append(p0, end);
        break;
      }

      //assert('\\' == *p);
      r.append(p0, std::size_t(p - p0));

      if (end == ++p) [[unlikely]] // trailing lone backslash
      {
        r += '\\';
        break;
      }

      switch (auto c(*p++); c)
      {
        case 'b': c = '\b'; [[fallthrough]];
        case '"': case '\\': case '/':
        lpsh: r += c; break;
        case 'f': c = '\f'; goto lpsh;
        case 'n': c = '\n'; goto lpsh;
        case 'r': c = '\r'; goto lpsh;
        case 't': c = '\t'; goto lpsh;
        case 'u':
          if (end - p >= 4)
            if (auto const [cp, ok](hex4(p)); ok)
            {
              p += 4;

              auto u(cp);

              if (auto const hi(cp - 0xD800u); hi < 0x800u) // surrogate
              {
                u = 0xFFFDu; // lone surrogate → U+FFFD
                if (hi < 0x400u && end - p >= 6 && *p == '\\' && p[1] == 'u')
                  if (auto const [lo, ok](hex4(p + 2)); ok &&
                    lo - 0xDC00u < 0x400u)
                    u = 0x10000u + (hi << 10u) + (lo - 0xDC00u), p += 6;
              }

              if (u < 0x80u) { c = char(u); goto lpsh; }
              else
                switch (S::uchar const b((u >= 0x800u) + (u >= 0x10000u)); b)
                {
                  char buf[4];
                  case 2:  buf[3] = char(0x80_uc | (u & 0x3F_uc)), u >>= 6;[[fallthrough]];
                  case 1:  buf[2] = char(0x80_uc | (u & 0x3F_uc)), u >>= 6;[[fallthrough]];
                  default: buf[1] = char(0x80_uc | (u & 0x3F_uc));
                           *buf   = char(~0x3Fu >> b | u >> 6);
                           r.append(buf, b + 2u);
                }
              break;
            } [[fallthrough]];
        default:
          r.append(p - 2, 2);
      }

      p0 = p;                   // literal run restarts after the escape
    }

    return r;
  }
#endif
