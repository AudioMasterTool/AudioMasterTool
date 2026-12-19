#include "TestFramework.h"
#include "update/Version.h"

using namespace amt::update;

TEST_CASE ("Actualizaciones: versiones")
{
    auto v = parseVersion ("v0.5.0");
    CHECK (v.has_value() && (*v)[0] == 0 && (*v)[1] == 5 && (*v)[2] == 0);
    v = parseVersion ("1.12");
    CHECK (v.has_value() && (*v)[1] == 12 && (*v)[2] == 0);
    CHECK (! parseVersion ("").has_value());
    CHECK (! parseVersion ("v").has_value());
    CHECK (! parseVersion ("1").has_value());
    CHECK (! parseVersion ("1.2.3.4").has_value());
    CHECK (! parseVersion ("1.2-beta").has_value());
    CHECK (! parseVersion ("1..2").has_value());
    CHECK (! parseVersion ("12345678.0").has_value());

    CHECK (compareVersions (*parseVersion ("0.5.0"), *parseVersion ("0.10.0")) < 0);
    CHECK (compareVersions (*parseVersion ("1.0.0"), *parseVersion ("0.99.99")) > 0);
    CHECK (compareVersions (*parseVersion ("v2.1"), *parseVersion ("2.1.0")) == 0);
    CHECK (toString ({ 3, 4, 5 }) == "3.4.5");
}

TEST_CASE ("Actualizaciones: huellas")
{
    const std::string h1 (64, 'a'), h2 (64, 'b');
    const std::string sums = h1 + "  AudioMasterTool-windows-x64.zip\r\n" + h2 + " *otro.zip\n" + "basura\n";
    CHECK (findChecksum (sums, "AudioMasterTool-windows-x64.zip") == h1);
    CHECK (findChecksum (sums, "otro.zip") == h2);
    CHECK (findChecksum (sums, "nada.zip").empty());
    CHECK (findChecksum ("ABC  x.zip", "x.zip").empty());

    CHECK (checksumFromDigest ("sha256:" + std::string (64, 'C')) == std::string (64, 'c'));
    CHECK (checksumFromDigest ("sha1:abc").empty());
    CHECK (checksumFromDigest ("sha256:1234").empty());
}
