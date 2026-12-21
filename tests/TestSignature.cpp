#include "TestFramework.h"

#include "update/Signature.h"

using namespace amt::update;

TEST_CASE ("Firma: vector de prueba de Ed25519 (RFC 8032, prueba 1)")
{
    const auto seed = fromHex<32> ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
    REQUIRE (seed.has_value());
    const auto pair = keyPairFromSeed (*seed);
    CHECK (toHex (pair.publicKey.data(), pair.publicKey.size())
           == "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
    const auto s = sign (pair.secretKey, "");
    CHECK (toHex (s.data(), s.size())
           == "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065"
              "224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
    CHECK (verify (pair.publicKey, "", s));
}

TEST_CASE ("Firma: la línea firmada de un paquete solo vale para ese paquete y esa huella")
{
    std::array<std::uint8_t, 32> seed {};
    for (std::size_t i = 0; i < seed.size(); ++i)
        seed[i] = static_cast<std::uint8_t> (i * 7 + 3);
    const auto pair = keyPairFromSeed (seed);
    const std::string hash (64, 'a');
    const auto statement = signedStatement ("AudioMasterTool-windows-x64.zip", "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    CHECK (statement == "AudioMasterTool AudioMasterTool-windows-x64.zip sha256:" + hash);

    const auto s = sign (pair.secretKey, statement);
    CHECK (verify (pair.publicKey, statement, s));
    // Otra huella, otro paquete u otra firma: no vale
    CHECK (! verify (pair.publicKey, signedStatement ("AudioMasterTool-windows-x64.zip", std::string (64, 'b')), s));
    CHECK (! verify (pair.publicKey, signedStatement ("otro.zip", hash), s));
    auto bad = s;
    bad[10] ^= 1;
    CHECK (! verify (pair.publicKey, statement, bad));
    // Otra clave pública: no vale
    seed[0] ^= 0xff;
    const auto other = keyPairFromSeed (seed);
    CHECK (! verify (other.publicKey, statement, s));

    // Ida y vuelta por texto
    const auto text = toHex (s.data(), s.size());
    const auto back = parseSignature ("  " + text + "\r\n");
    REQUIRE (back.has_value());
    CHECK (*back == s);
    CHECK (! parseSignature (text.substr (2)).has_value());
    CHECK (! parsePublicKey (std::string (64, 'g')).has_value());
    CHECK (parsePublicKey (toHex (pair.publicKey.data(), 32)).has_value());
}
