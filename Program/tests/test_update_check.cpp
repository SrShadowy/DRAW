// F37 — comparação de versões e leitura da release do GitHub (funções puras, sem rede).
#include "../src/ui/dialogs/update_checker.hpp"
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void TestNormalize() {
    std::cout << "[1] NormalizeVersion tira v, espaços e pré-release..." << std::endl;
    assert(NormalizeVersion("v0.2.20") == "0.2.20");
    assert(NormalizeVersion("  V1.0  ") == "1.0");
    assert(NormalizeVersion("0.3.0-beta.2") == "0.3.0");
    assert(NormalizeVersion("0.3.0+build7") == "0.3.0");
}

void TestCompare() {
    std::cout << "[2] CompareVersions compara número a número..." << std::endl;
    assert(CompareVersions("0.2.20", "0.2.19") > 0);
    assert(CompareVersions("0.2.19", "0.2.20") < 0);
    assert(CompareVersions("v0.2.19", "0.2.19") == 0);
    assert(CompareVersions("0.2.10", "0.2.9") > 0);   // não é comparação de texto
    assert(CompareVersions("0.3", "0.2.99") > 0);
    assert(CompareVersions("0.2.19.0", "0.2.19") == 0);
    assert(IsNewerVersion("v0.10.0", "0.9.9"));
    assert(!IsNewerVersion("0.2.19", "0.2.19"));
    assert(!IsNewerVersion("0.2.18", "0.2.19"));
}

void TestParseRelease() {
    std::cout << "[3] ParseLatestReleaseJson lê tag_name e html_url..." << std::endl;
    const QByteArray json =
        R"({"tag_name":"v0.2.20","html_url":"https://github.com/SrShadowy/DRAW/releases/tag/v0.2.20"})";
    QString tag;
    QString url;
    assert(ParseLatestReleaseJson(json, tag, url));
    assert(tag == "v0.2.20");
    assert(url == "https://github.com/SrShadowy/DRAW/releases/tag/v0.2.20");
    assert(IsNewerVersion(tag, "0.2.19"));

    // Sem html_url: cai na página de releases.
    assert(ParseLatestReleaseJson(R"({"tag_name":"0.2.20"})", tag, url));
    assert(url == QString::fromLatin1(kUpdateFallbackDownloadUrl));

    // html_url fora do repositório ou sem https também cai no endereço fixo.
    const char* bad_urls[] = {
        R"(http://github.com/SrShadowy/DRAW/releases/tag/v9)",
        R"(https://evil.example/SrShadowy/DRAW/releases/tag/v9)",
        R"(https://github.com/Outro/DRAW/releases/tag/v9)",
        R"(https://github.com/SrShadowy/DRAW-evil/releases/tag/v9)",
        R"(https://github.com/SrShadowy/DRAW)",
        R"(https://github.com/SrShadowy/DRAW/files/12345/DRAW.zip)",
        R"(https://github.com/SrShadowy/DRAW/releases/../../../outro/projeto)",
        R"(https://github.com/SrShadowy/DRAW/releases/%2e%2e/%2e%2e/%2e%2e/outro/projeto)",
    };
    for (const char* bad : bad_urls) {
        const QByteArray json_bad =
            QByteArray(R"({"tag_name":"v9.9.9","html_url":")") + QByteArray(bad) + QByteArray(R"("})");
        assert(ParseLatestReleaseJson(json_bad, tag, url));
        assert(tag == "v9.9.9");
        assert(url == QString::fromLatin1(kUpdateFallbackDownloadUrl));
    }

    // JSON inválido ou sem tag: recusa sem travar.
    assert(!ParseLatestReleaseJson("{nao e json", tag, url));
    assert(!ParseLatestReleaseJson(R"({"tag_name":""})", tag, url));
    assert(!ParseLatestReleaseJson(QByteArray(), tag, url));
}

void TestParseReleaseUrl() {
    std::cout << "[4] ParseTagFromReleaseUrl lê a tag do Location do fallback..." << std::endl;
    QString tag;
    // Caminho absoluto, como o GitHub devolve no 302.
    assert(ParseTagFromReleaseUrl("https://github.com/SrShadowy/DRAW/releases/tag/v0.2.20", tag));
    assert(tag == "v0.2.20");
    assert(IsNewerVersion(tag, "0.2.19"));
    // Caminho relativo e sufixo de query/âncora.
    assert(ParseTagFromReleaseUrl("/releases/tag/v0.2.20?expanded=true", tag));
    assert(tag == "v0.2.20");
    assert(ParseTagFromReleaseUrl("/releases/tag/v0.2.20#notes", tag));
    assert(tag == "v0.2.20");
    // Sem tag ou página errada: recusa.
    assert(!ParseTagFromReleaseUrl("/SrShadowy/DRAW/releases", tag));
    assert(!ParseTagFromReleaseUrl("/releases/tag/", tag));
    assert(!ParseTagFromReleaseUrl(QString(), tag));
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestNormalize();
    TestCompare();
    TestParseRelease();
    TestParseReleaseUrl();
    std::cout << "[PASS] UpdateCheck: all 4 checks passed." << std::endl;
    return 0;
}
