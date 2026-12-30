#if (defined(__GNUC__) || defined(__cpp_lib_simd)) &&\
  !defined(J50N_SLOW) && !defined(J50N_SWAR) &&\
  (defined(__SSE__) || defined(__ARM_NEON) || defined(__riscv_vector) ||\
  defined(__wasm_simd128__))
  #if defined(__cpp_lib_simd)
  using svector_type = std::simd::vec<signed char,
    std::min<std::ptrdiff_t>(std::simd::vec<signed char>::size, 16)>;
  using vector_type = std::simd::vec<unsigned char,
    std::min<std::ptrdiff_t>(std::simd::vec<unsigned char>::size, 16)>;
  #elif defined(__ARM_NEON) || defined(__SSE2__) || defined(__riscv_vector) ||\
    defined(__wasm_simd128__)
  using svector_type = signed char __attribute__ ((vector_size (16)));
  using vector_type = unsigned char __attribute__ ((vector_size (16)));
  #else
  using svector_type = signed char __attribute__ ((vector_size (8)));
  using vector_type = unsigned char __attribute__ ((vector_size (8)));
  #endif

  template <unsigned char Char>
  [[nodiscard]] static constexpr vector_type splat() noexcept
  {
    return Char | vector_type{};
  }

  [[nodiscard]] static auto movemask(auto const& v) noexcept
  {
    #if defined(__cpp_lib_simd)
    if constexpr(std::endian::big == std::endian::native)
      return std::uint16_t(std::byteswap(v).to_ullong());
    else
      return std::uint16_t(v.to_ullong());
    #elif defined(__SSE2__)
    return std::uint16_t(_mm_movemask_epi8(__m128i(v)));
    #elif defined(__wasm_simd128__)
    return std::uint16_t(wasm_i8x16_bitmask(v128_t(v)));
    #elif defined(__SSE__)
    return std::uint8_t(_mm_movemask_pi8(__m64(v)));
    #elif defined(__ARM_NEON)
    #if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    auto const w0(vrev64q_u8(uint8x16_t(v)));
    auto const vin(vextq_u8(w0, w0, 8));
    #else
    auto const vin{uint8x16_t(v)};
    #endif
    auto const v16(vreinterpretq_u16_u8(vshrq_n_u8(vin, 7)));
    auto const v32(vreinterpretq_u32_u16(vsraq_n_u16(v16, v16, 7)));
    auto const v64(vreinterpretq_u64_u32(vsraq_n_u32(v32, v32, 14)));
    auto const b(vreinterpretq_u8_u64(vsraq_n_u64(v64, v64, 28)));
    return std::uint16_t(vgetq_lane_u8(b, 0) | vgetq_lane_u8(b, 8) << 8);
    #elif defined(__riscv_vector)
    auto const vl(__riscv_vsetvl_e8m1(16));
    auto vin(__riscv_vle8_v_u8m1(
      reinterpret_cast<std::uint8_t const*>(&v), vl));
    #if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    alignas(16) static constexpr std::uint8_t reversed_indices[16]{
      15, 14, 13, 12, 11, 10, 9, 8,
      7, 6, 5, 4, 3, 2, 1, 0
    };
    vin = __riscv_vrgather_vv_u8m1(
      vin, __riscv_vle8_v_u8m1(reversed_indices, vl), vl);
    #endif
    auto const high(__riscv_vmsgeu_vx_u8m1_b8(vin, 0x80, vl));
    auto const bits(__riscv_vmerge_vxm_u8m1(
        __riscv_vmv_v_x_u8m1(0, vl), 1, high, vl));
    auto const wbits(__riscv_vwcvtu_x_x_v_u16m2(bits, vl));
    auto const terms(__riscv_vsll_vv_u16m2(
        wbits, __riscv_vwcvtu_x_x_v_u16m2(__riscv_vid_v_u8m1(vl), vl), vl));
    auto const sum(__riscv_vredsum_vs_u16m2_u16m1(
        terms, __riscv_vmv_v_x_u16m1(0, 1), vl));
    return std::uint16_t(__riscv_vmv_x_s_u16m1_u16(sum));
    #else
    if constexpr(std::endian::big == std::endian::native)
      return std::uint8_t(((std::uint64_t(v) & 0x8080808080808080u) >> 7) *
        0x8040201008040201u >> 56);
    else
      return std::uint8_t(((std::uint64_t(v) & 0x8080808080808080u) *
        0x0002040810204081u) >> 56);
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
        w = [&]<auto... J>(std::index_sequence<J...>) noexcept
          {
            auto const word([&]<std::size_t K>() noexcept
              {
                constexpr std::uint64_t pad(0x2121212121212121u);
                constexpr auto off(K * sizeof(std::uint64_t));
                std::uint64_t v;
 
                if (rem >= off + sizeof v) // whole word
                  std::memcpy(&v, i + off, sizeof v);
                else if (rem <= off) // nothing left
                  v = pad;
                else
                {
                  if constexpr(std::endian::big == std::endian::native)
                    v = pad >> CHAR_BIT * (rem - off);
                  else
                    v = pad << CHAR_BIT * (rem - off);

                  v |= [&]<auto... I>(std::index_sequence<I...>) noexcept
                    {
                      return ([&]() noexcept
                        {
                          constexpr std::size_t n(std::size_t(1) << I);
                          auto const o(rem & (n - 1));
                          std::uint64_t u{};

                          if (rem & n)
                            std::memcpy(&u, i + off + o, n);

                          if constexpr(std::endian::big ==
                            std::endian::native)
                            return u >> CHAR_BIT * o;
                          else
                            return u << CHAR_BIT * o;
                      }() | ...);
                    }(std::make_index_sequence<3>{});
                }

                return v;
              });

            using V = std::uint64_t __attribute__ ((vector_size (sizeof(w))));
 
            return decltype(w)(V{word.template operator()<J>()...});
          }(std::make_index_sequence<sizeof(w) / sizeof(std::uint64_t)>{});

      if (auto m(movemask(('"' == w) | ('\\' == w) |
        (svector_type(w) < 0x20))); m)
        do
        {
          auto const lane(unsigned(std::countr_zero(m)));
          m >>= lane;

          switch (uchar const b(*(i += lane)); b)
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

              if (m >>= 2; 'u' == *i)
              {
                if ((end - i < 5 || !is_hex(*++i) || !is_hex(*++i) ||
                  !is_hex(*++i) || !is_hex(*++i)))
                  return decltype(i){};

                m >>= 4; // 4 hex digits
              }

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

              m >>= 2 + (b >= 0xE0_uc) + (b >= 0xF0_uc);  // remaining continuation bytes
          }
        } while (++i, m);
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
        w = [&]<auto... J>(std::index_sequence<J...>) noexcept
          {
            auto const word([&]<std::size_t K>() noexcept
              {
                constexpr std::uint64_t pad(0x2121212121212121u);
                constexpr auto off(K * sizeof(std::uint64_t));
                std::uint64_t v;
 
                if (rem >= off + sizeof v) // whole word
                  std::memcpy(&v, i + off, sizeof v);
                else if (rem <= off) // nothing left
                  v = pad;
                else
                {
                  if constexpr(std::endian::big == std::endian::native)
                    v = pad >> CHAR_BIT * (rem - off);
                  else
                    v = pad << CHAR_BIT * (rem - off);

                  v |= [&]<auto... I>(std::index_sequence<I...>) noexcept
                    {
                      return ([&]() noexcept
                        {
                          constexpr std::size_t n(std::size_t(1) << I);
                          auto const o(rem & (n - 1));
                          std::uint64_t u{};

                          if (rem & n)
                            std::memcpy(&u, i + off + o, n);

                          if constexpr(std::endian::big ==
                            std::endian::native)
                            return u >> CHAR_BIT * o;
                          else
                            return u << CHAR_BIT * o;
                        }() | ...);
                    }(std::make_index_sequence<3>{});
                  }
 
                return v;
              });
 
            using V = std::uint64_t __attribute__ ((vector_size (sizeof(w))));
 
            return decltype(w)(V{word.template operator()<J>()...});
          }(std::make_index_sequence<sizeof(w) / sizeof(std::uint64_t)>{});

     if (auto const m(movemask((svector_type(w + 1) < 0x22) |
        (w == ':') | (w == ',') | ((w | 0x20_uc) == '}'))); m)
      {
        uchar const b(*(i += std::countr_zero(m)));

        return ((uchar(b - 0x20_uc) <= 0x5E_uc) || // b ∈ [0x20, 0x7E]
          (b < 0x20_uc && uchar(0x2600u >> b) & 1_uc)) ? // b < 0x20 and tab / LF / CR (0x09, 0x0A, 0x0D)
          i : decltype(i){};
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

    auto const end(sv.data() + sv.size());

    for (auto p(sv.data()), p0(p);;)
    {
      auto const rem(std::size_t(end - p));
      vector_type w;

      if (rem >= sizeof w)
        std::memcpy(&w, p, sizeof w);
      else
        w = [&]<auto... J>(std::index_sequence<J...>) noexcept
          {
            auto const word([&]<std::size_t K>() noexcept
              {
                constexpr auto off(K * sizeof(std::uint64_t));
                std::uint64_t v;

                if (rem >= off + sizeof v) // whole word
                  std::memcpy(&v, p + off, sizeof v);
                else if (rem <= off) // nothing left
                  v = {};
                else
                  v = [&]<auto... I>(std::index_sequence<I...>) noexcept
                    {
                      return ([&]() noexcept
                        {
                          constexpr std::size_t n(std::size_t(1) << I);
                          auto const o(rem & (n - 1));
                          std::uint64_t u{};

                          if (rem & n)
                            std::memcpy(&u, p + off + o, n);

                          if constexpr(std::endian::big ==
                            std::endian::native)
                            return u >> CHAR_BIT * o;
                          else
                            return u << CHAR_BIT * o;
                        }() | ...);
                    }(std::make_index_sequence<3>{});

                return v;
              });
 
            using V = std::uint64_t __attribute__ ((vector_size (sizeof(w))));
 
            return decltype(w)(V{word.template operator()<J>()...});
          }(std::make_index_sequence<sizeof(w) / sizeof(std::uint64_t)>{});

      if (auto m(movemask('\\' == w)); m)
      {
        do
        {
          auto const lane(unsigned(std::countr_zero(m)));
          m >>= lane;

          r.append(p0, std::size_t((p += lane) - p0)); //assert('\\' == *p);

          if (end == ++p) [[unlikely]] // trailing lone backslash
            return r += '\\';

          switch (auto c(*p++); c)
          {
            case 'b': c = '\b'; [[fallthrough]];
            case '"': case '\\': case '/': m >>= 2;
            lpsh: r += c; break;
            case 'f': m >>= 2, c = '\f'; goto lpsh;
            case 'n': m >>= 2, c = '\n'; goto lpsh;
            case 'r': m >>= 2, c = '\r'; goto lpsh;
            case 't': m >>= 2, c = '\t'; goto lpsh;
            case 'u':
              if (end - p >= 4)
                if (auto const [cp, ok](hex4(p)); ok)
                {
                  p += 4;
                  m >>= 6;

                  auto u(cp);

                  if (auto const hi(cp - 0xD800u); hi < 0x800u) // surrogate
                  {
                    u = 0xFFFDu; // lone surrogate → U+FFFD
                    if (hi < 0x400u && end - p >= 6 && *p == '\\' && p[1] == 'u')
                      if (auto const [lo, ok](hex4(p + 2)); ok &&
                        lo - 0xDC00u < 0x400u)
                        u = 0x10000u + (hi << 10u) + (lo - 0xDC00u), p += 6, m >>= 6;
                  }

                  if (u < 0x80u) { c = char(u); goto lpsh; }
                  else
                    switch (uchar const b((u >= 0x800u) + (u >= 0x10000u)); b)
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
              m >>= 2, r.append(p - 2, 2);
          }

          p0 = p;                   // literal run restarts after the escape
        }
        while (m);
      }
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
    }

    return r;
  }
#elif defined(J50N_SLOW)
  [[nodiscard]] static auto str_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;; ++i)
    {
      if (i = std::find_if(i, end,
        [](uchar const b) noexcept { return b < 0x20 || b >= 0x80 ||
          b == '"' || b == '\\'; }); end == i)
        return decltype(i){};

      switch (uchar const b(*i); b)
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
    }
  }

  static auto bare_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    if (i = std::find_if(i, end,
      [](uchar const b) noexcept { return b <= 0x20_uc || b >= 0x7F_uc ||
        b == ':' || b == ',' || (b & 0xdf_uc) == ']'; }); end == i)
      return end;

    uchar const b(*i);
    return ((uchar(b - 0x20_uc) <= 0x5E_uc) ||         // b ∈ [0x20, 0x7E]
      (b < 0x20_uc && (uchar(0x2600u >> b) & 1_uc))) ? // tab / LF / CR
      i : decltype(i){};
  }

  [[nodiscard]] static std::string unescape(std::string_view const sv)
  {
    using namespace j50n_::detail;

    std::string r;
    r.reserve(sv.size());

    auto const end(sv.data() + sv.size());

    for (auto p(sv.data()), p0(p);;)
    {
      if (p = std::find(p, end, '\\'); end == p)
      { // skip the literal run: find the next backslash.
        r.append(p0, end);
        break;
      }

      r.append(p0, std::size_t(p - p0));

      if (end == ++p) [[unlikely]] // trailing lone backslash
      {
        r += '\\';
        break;
      }

      switch (S::uchar c(*p++); c)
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
                switch (uchar const b((u >= 0x800u) + (u >= 0x10000u)); b)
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
  using uintarch_t = std::size_t;

  template <typename T> requires std::is_trivially_copyable_v<T>
  [[nodiscard]] static constexpr T byteswap(T const value) noexcept
  {
    return []<auto ...I>(auto&& a, std::index_sequence<I...>) noexcept
      {
        return std::bit_cast<T>(std::array{a[sizeof(T) - 1 - I]...});
      }(std::bit_cast<std::array<std::byte const, sizeof(T)>>(value),
        std::make_index_sequence<sizeof(T)>{});
  }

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

  [[nodiscard]] static auto str_end(auto i, decltype(i) const end) noexcept
  {
    using namespace j50n_::detail;

    for (;;)
    {
      auto const rem(std::size_t(end - i));
      uintarch_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
      {
        if constexpr(std::endian::big == std::endian::native)
          w = splat<decltype(w)>('!') >> CHAR_BIT * rem;
        else
          w = splat<decltype(w)>('!') << CHAR_BIT * rem;

        w |= [&]<auto... I>(auto i, std::index_sequence<I...>) noexcept
          {
            return ([&]() noexcept
              {
                constexpr std::size_t n(std::size_t(1) << I);
                auto const o(rem & (n - 1)); // bytes taken by smaller chunks
                decltype(w) v{};

                if (rem & n)
                  std::memcpy(&v, i + o, n);

                if constexpr(std::endian::big == std::endian::native)
                  return v >> CHAR_BIT * o;
                else
                  return v << CHAR_BIT * o;
              }() | ...);
          }(i, std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});
      }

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
      uintarch_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, i, sizeof w);
      else
      {
        if constexpr(std::endian::big == std::endian::native)
          w = splat<decltype(w)>('!') >> CHAR_BIT * rem;
        else
          w = splat<decltype(w)>('!') << CHAR_BIT * rem;

        w |= [&]<auto... I>(auto i, std::index_sequence<I...>) noexcept
          {
            return ([&]() noexcept
              {
                constexpr std::size_t n(std::size_t(1) << I);
                auto const o(rem & (n - 1)); // bytes taken by smaller chunks
                decltype(w) v{};

                if (rem & n)
                  std::memcpy(&v, i + o, n);

                if constexpr(std::endian::big == std::endian::native)
                  return v >> CHAR_BIT * o;
                else
                  return v << CHAR_BIT * o;
              }() | ...);
          }(i, std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});
      }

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

    auto const end(sv.data() + sv.size());

    for (auto p(sv.data()), p0(p);;)
    {
      auto const rem(std::size_t(end - p));
      uintarch_t w;

      if (rem >= sizeof w)
        std::memcpy(&w, p, sizeof w);
      else
        w = [&]<auto... I>(auto i, std::index_sequence<I...>) noexcept
          {
            return (
              [&]() noexcept
              {
                constexpr std::size_t n(std::size_t(1) << I);
                auto const o(rem & (n - 1)); // bytes taken by smaller chunks
                decltype(w) v{};

                if (rem & n)
                  std::memcpy(&v, i + o, n);

                if constexpr(std::endian::big == std::endian::native)
                  return v >> CHAR_BIT * o;
                else
                  return v << CHAR_BIT * o;
              }() | ...
            );
          }(p, std::make_index_sequence<std::bit_width(sizeof(w)) - 1>{});

      if constexpr(std::endian::big == std::endian::native)
        w = byteswap(w);

      if (auto const m(has_zero(w ^ splat<decltype(w)>('\\'))); m)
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
                switch (uchar const b((u >= 0x800u) + (u >= 0x10000u)); b)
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
