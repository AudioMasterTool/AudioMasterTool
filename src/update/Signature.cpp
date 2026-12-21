#include "update/Signature.h"

#include <monocypher.h>
#include <monocypher-ed25519.h>

#include <cctype>

namespace amt::update
{
    KeyPair keyPairFromSeed (std::array<std::uint8_t, 32> seed)
    {
        KeyPair pair;
        crypto_ed25519_key_pair (pair.secretKey.data(), pair.publicKey.data(), seed.data());   // borra la semilla
        crypto_wipe (seed.data(), seed.size());
        return pair;
    }

    std::string signedStatement (std::string_view packageName, std::string_view sha256Hex)
    {
        std::string hash (sha256Hex);
        for (auto& c : hash)
            c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        return "AudioMasterTool " + std::string (packageName) + " sha256:" + hash;
    }

    SignatureBytes sign (const SecretKey& secretKey, std::string_view message)
    {
        SignatureBytes s {};
        crypto_ed25519_sign (s.data(), secretKey.data(), reinterpret_cast<const std::uint8_t*> (message.data()), message.size());
        return s;
    }

    bool verify (const PublicKey& publicKey, std::string_view message, const SignatureBytes& signature)
    {
        return crypto_ed25519_check (signature.data(), publicKey.data(),
                                     reinterpret_cast<const std::uint8_t*> (message.data()), message.size()) == 0;
    }

    std::string toHex (const std::uint8_t* data, std::size_t size)
    {
        static const char* digits = "0123456789abcdef";
        std::string out;
        out.reserve (size * 2);
        for (std::size_t i = 0; i < size; ++i)
        {
            out += digits[data[i] >> 4];
            out += digits[data[i] & 15];
        }
        return out;
    }

    template <std::size_t N>
    std::optional<std::array<std::uint8_t, N>> fromHex (std::string_view text)
    {
        while (! text.empty() && std::isspace (static_cast<unsigned char> (text.front())))
            text.remove_prefix (1);
        while (! text.empty() && std::isspace (static_cast<unsigned char> (text.back())))
            text.remove_suffix (1);
        if (text.size() != N * 2)
            return std::nullopt;
        auto value = [] (char c) -> int
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        std::array<std::uint8_t, N> out {};
        for (std::size_t i = 0; i < N; ++i)
        {
            const int hi = value (text[2 * i]), lo = value (text[2 * i + 1]);
            if (hi < 0 || lo < 0)
                return std::nullopt;
            out[i] = static_cast<std::uint8_t> (hi * 16 + lo);
        }
        return out;
    }

    template std::optional<std::array<std::uint8_t, 32>> fromHex<32> (std::string_view);
    template std::optional<std::array<std::uint8_t, 64>> fromHex<64> (std::string_view);

    std::optional<PublicKey> parsePublicKey (std::string_view hex)          { return fromHex<32> (hex); }
    std::optional<SecretKey> parseSecretKey (std::string_view hex)          { return fromHex<64> (hex); }
    std::optional<SignatureBytes> parseSignature (std::string_view hex)     { return fromHex<64> (hex); }
}
