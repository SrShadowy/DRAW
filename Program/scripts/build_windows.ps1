# ==============================================================================
# DRAW: Build e Empacotamento para Windows (x64)
#
# Gera um pacote PORTATIL (o .zip roda em qualquer Windows x64, sem Qt instalado) e, com o Inno Setup
# na maquina, tambem o INSTALADOR, a partir da mesma pasta ja validada.
#
# Uso tipico:
#   powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1
#   powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1 -Version 0.1.0 -Publish
#
# O script detecta sozinho o kit do Qt Creator (Qt + MinGW/MSVC + Ninja) quando
# -QtDir nao e informado, e valida o pacote executando o binario com PATH minimo.
# ==============================================================================
[CmdletBinding()]
param(
    [string]$Generator = "Ninja",
    [string]$BuildType = "Release",
    [string]$QtDir = $env:QT_DIR,
    [ValidateSet("standard", "baseline", "sse4", "avx2", "native")]
    [string]$ArchTarget = "standard",
    [string]$Version = "",
    [switch]$Clean,
    [switch]$SkipSmoke,
    [switch]$Installer,   # sem o Inno Setup, falha em vez de gerar so o zip
    [switch]$Publish
)

$ErrorActionPreference = "Continue"

# ------------------------------------------------------------------------------
# 0. Caminhos base
# ------------------------------------------------------------------------------
$ScriptDir = $PSScriptRoot
$RootDir = (Resolve-Path (Join-Path $ScriptDir "..\..")).Path
$DistRoot = Join-Path $RootDir "dist"
$DistDir = Join-Path $DistRoot "DRAW-Windows-x64"
$ZipName = "DRAW-Windows-x64.zip"

function Write-Step([string]$Text) { Write-Host ">> $Text" -ForegroundColor Yellow }
function Write-Ok([string]$Text) { Write-Host "   $Text" -ForegroundColor Green }
function Write-Info([string]$Text) { Write-Host "   $Text" -ForegroundColor DarkGray }
function Write-Fail([string]$Text) { Write-Host "ERRO: $Text" -ForegroundColor Red }

function Stop-WithError([string]$Message, [string[]]$Hints) {
    Write-Fail $Message
    foreach ($h in $Hints) { Write-Host "  - $h" -ForegroundColor Yellow }
    exit 1
}

# Executa um comando nativo sem deixar o PowerShell 5.1 tratar stderr como erro fatal.
function Invoke-Native {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [string[]]$Arguments = @(),
        [string]$Description = ""
    )
    if ($Description) { Write-Info $Description }
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & $FilePath @Arguments 2>&1 | ForEach-Object { Write-Host $_ }
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
    }
    return $code
}

# ------------------------------------------------------------------------------
# 1. Deteccao do Qt (aceita kit do Qt Creator, qt.io installer ou CI)
# ------------------------------------------------------------------------------
function Test-QtRoot([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { return $false }
    return (Test-Path (Join-Path $Path "lib\cmake\Qt6\Qt6Config.cmake"))
}

function Resolve-QtRoot {
    # Env vars e descoberta (qmake/PATH/varredura) so entram quando o usuario
    # nao fixou -QtDir. Se fixou, o valor e definitivo: cair no auto-detect
    # esconderia um caminho errado e geraria pacote com outro kit.
    if ($QtDir) {
        if (-not (Test-QtRoot $QtDir)) { return $null }
        return (Resolve-Path $QtDir).Path
    }

    $candidates = @()
    if ($env:QT_ROOT_DIR) { $candidates += $env:QT_ROOT_DIR }
    if ($env:QTDIR) { $candidates += $env:QTDIR }
    if ($env:QT_DIR) { $candidates += $env:QT_DIR }
    # Qt6_DIR aponta para <prefix>/lib/cmake/Qt6: sobe tres niveis ate o prefixo.
    if ($env:Qt6_DIR) {
        $candidates += (Split-Path (Split-Path (Split-Path $env:Qt6_DIR -Parent) -Parent) -Parent)
    }

    foreach ($candidate in $candidates) {
        if (Test-QtRoot $candidate) { return (Resolve-Path $candidate).Path }
    }

    foreach ($qmake in @(Get-Command "qmake6.exe", "qmake.exe" -ErrorAction SilentlyContinue)) {
        $prefix = & $qmake.Source -query QT_INSTALL_PREFIX 2>$null
        if ($prefix -and (Test-QtRoot $prefix.Trim())) { return (Resolve-Path $prefix.Trim()).Path }
    }

    # Varredura: maior versao instalada em C:\Qt, preferindo kit compativel.
    $qtBases = @()
    if ($env:ProgramFiles) { $qtBases += (Join-Path $env:ProgramFiles "Qt") }
    $qtBases += "C:\Qt"
    $found = @()
    foreach ($base in $qtBases) {
        if (-not (Test-Path $base)) { continue }
        foreach ($verDir in Get-ChildItem $base -Directory -ErrorAction SilentlyContinue) {
            foreach ($kitDir in Get-ChildItem $verDir.FullName -Directory -ErrorAction SilentlyContinue) {
                if (Test-QtRoot $kitDir.FullName) {
                    $found += [pscustomobject]@{
                        Path    = $kitDir.FullName
                        Version = $verDir.Name
                        Kit     = $kitDir.Name
                    }
                }
            }
        }
    }
    if ($found.Count -eq 0) { return $null }

    $hasCl = $null -ne (Get-Command "cl.exe" -ErrorAction SilentlyContinue)
    $preferredKit = if ($hasCl) { "msvc" } else { "mingw" }
    $sorted = $found |
        Sort-Object @{ Expression = { if ($_.Kit -like "$preferredKit*") { 0 } else { 1 } } },
                    @{ Expression = { [version]($_.Version) } } -Descending
    return $sorted[0].Path
}

# ------------------------------------------------------------------------------
# 2. Deteccao da toolchain (MinGW do Qt ou MSVC)
# ------------------------------------------------------------------------------
function Get-MingwVersionKey([string]$Name) {
    # "mingw1310_64" -> 1310 ; "mingw810_64" -> 810. Ordenar como texto erra (8 > 1).
    $m = [regex]::Match($Name, "mingw(\d+)_")
    if ($m.Success) { return [int]$m.Groups[1].Value }
    return 0
}

function Resolve-MingwBin([string]$QtRoot) {
    # 1) O proprio kit Qt sabe qual MinGW combina com ele: bin\qtenv2.bat.
    $qtenv = Join-Path $QtRoot "bin\qtenv2.bat"
    if (Test-Path $qtenv) {
        $line = Select-String -Path $qtenv -Pattern "^set\s+PATH=" -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($line) {
            $entries = ($line.Line -replace "^set\s+PATH=", "") -split ";"
            foreach ($entry in $entries) {
                $trimmed = $entry.Trim()
                if (-not $trimmed) { continue }
                $candidate = if ($trimmed -match "\\bin$") { $trimmed } else { Join-Path $trimmed "bin" }
                if (Test-Path (Join-Path $candidate "g++.exe")) { return $candidate }
            }
        }
    }
    # 2) Ferramentas instaladas junto do Qt (Tools\mingw*_64), maior versao primeiro.
    $toolsDir = Split-Path (Split-Path $QtRoot -Parent) -Parent
    $toolsDir = Join-Path $toolsDir "Tools"
    if (-not (Test-Path $toolsDir)) { $toolsDir = "C:\Qt\Tools" }
    if (Test-Path $toolsDir) {
        $mingws = Get-ChildItem $toolsDir -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
            Where-Object { Test-Path (Join-Path $_.FullName "bin\g++.exe") }
        if ($mingws.Count -gt 0) {
            $best = $mingws | Sort-Object @{ Expression = { Get-MingwVersionKey $_.Name } } -Descending |
                Select-Object -First 1
            return (Join-Path $best.FullName "bin")
        }
    }
    # 3) Ja no PATH
    $gpp = Get-Command "g++.exe" -ErrorAction SilentlyContinue
    if ($gpp) { return (Split-Path $gpp.Source -Parent) }
    return $null
}

function Import-MsvcEnvironment {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { return $false }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) { return $false }
    $vsDevCmd = Join-Path $vsPath "Common7\Tools\VsDevCmd.bat"
    if (-not (Test-Path $vsDevCmd)) { return $false }

    Write-Info "Carregando ambiente do Visual Studio: $vsPath"
    $output = & cmd.exe /c "`"$vsDevCmd`" -arch=x64 -host_arch=x64 >nul && set"
    foreach ($line in $output) {
        $idx = $line.IndexOf("=")
        if ($idx -le 0) { continue }
        $name = $line.Substring(0, $idx)
        $value = $line.Substring($idx + 1)
        if ($name -in @("PATH", "INCLUDE", "LIB", "LIBPATH")) {
            Set-Item -Path "Env:$name" -Value $value
        }
    }
    return ($null -ne (Get-Command "cl.exe" -ErrorAction SilentlyContinue))
}

function Resolve-Ninja {
    $ninja = Get-Command "ninja.exe" -ErrorAction SilentlyContinue
    if ($ninja) { return $ninja.Source }
    foreach ($base in @("C:\Qt\Tools\Ninja", (Join-Path (Split-Path $QtRoot -Parent) "..\Tools\Ninja"))) {
        $p = Join-Path $base "ninja.exe"
        if (Test-Path $p) { return (Resolve-Path $p).Path }
    }
    return $null
}

function Resolve-CMake {
    $cmake = Get-Command "cmake.exe" -ErrorAction SilentlyContinue
    if ($cmake) { return $cmake.Source }
    foreach ($base in @("C:\Qt\Tools\CMake_64\bin", "C:\Program Files\CMake\bin")) {
        $p = Join-Path $base "cmake.exe"
        if (Test-Path $p) { return $p }
    }
    return $null
}

# ------------------------------------------------------------------------------
# 3. Resolucao de versao do projeto
# ------------------------------------------------------------------------------
function Resolve-ProjectVersion {
    $cmakeFile = Join-Path $RootDir "CMakeLists.txt"
    if (Test-Path $cmakeFile) {
        $m = [regex]::Match((Get-Content $cmakeFile -Raw), "project\s*\([^)]*VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)")
        if ($m.Success) { return $m.Groups[1].Value }
    }
    return "0.0.0"
}

# ------------------------------------------------------------------------------
# 4. Checagem/limpeza de cache de build incompativel
# ------------------------------------------------------------------------------
function Reset-IncompatibleCache([string]$BuildDir, [string]$ExpectedCompiler) {
    $cache = Join-Path $BuildDir "CMakeCache.txt"
    if (-not (Test-Path $cache)) { return }
    $cachedCompiler = Select-String -Path $cache -Pattern "^CMAKE_CXX_COMPILER" -ErrorAction SilentlyContinue |
        Select-Object -First 1
    $cachedGenerator = Select-String -Path $cache -Pattern "^CMAKE_GENERATOR:INTERNAL=" -ErrorAction SilentlyContinue |
        Select-Object -First 1
    $mismatch = $false
    if ($cachedCompiler -and $ExpectedCompiler) {
        $value = (($cachedCompiler.Line -split "=", 2)[1]).Trim()
        if ($value) {
            # Compara caminho completo normalizado: trocar de mingw810 para
            # mingw1310 mantem o nome do executavel e so o caminho revela.
            $normalized = $value -replace "/", "\"
            $expected = $ExpectedCompiler -replace "/", "\"
            if (-not $normalized.Equals($expected, [System.StringComparison]::OrdinalIgnoreCase)) {
                $mismatch = $true
            }
        }
    }
    if ($cachedGenerator -and $Generator -eq "Ninja" -and $cachedGenerator.Line -notmatch "Ninja") { $mismatch = $true }
    if (-not $mismatch) { return }

    Write-Host "   AVISO: cache de build incompativel detectado (gerador/compilador mudou)." -ForegroundColor Yellow
    Write-Host "          Limpando configuração em: $BuildDir" -ForegroundColor Yellow
    Remove-Item -Recurse -Force (Join-Path $BuildDir "CMakeFiles") -ErrorAction SilentlyContinue
    Remove-Item -Force $cache -ErrorAction SilentlyContinue
    Remove-Item -Force (Join-Path $BuildDir "build.ninja") -ErrorAction SilentlyContinue
}

# ------------------------------------------------------------------------------
# 5. Fechamento de dependencias nao-Qt (windeployqt nao cobre OpenMP/libgomp)
# ------------------------------------------------------------------------------
function Get-ImportedDlls([string]$Binary, [string]$Objdump) {
    $names = @()
    $out = & $Objdump -p $Binary 2>$null
    foreach ($line in $out) {
        $m = [regex]::Match($line, "DLL Name:\s*(.+?)\s*$")
        if ($m.Success) { $names += $m.Groups[1].Value }
    }
    return $names
}

function Complete-RuntimeClosure([string]$DistPath, [string[]]$SearchDirs, [string]$Objdump) {
    if (-not $Objdump -or -not (Test-Path $Objdump)) {
        Write-Info "objdump indisponivel: pulando fechamento automatico de DLLs."
        return
    }
    $copied = @()
    for ($round = 0; $round -lt 8; $round++) {
        $changed = $false
        foreach ($binary in @(Get-ChildItem $DistPath -Recurse -Filter "*.dll" -File) + @(Get-ChildItem $DistPath -Filter "*.exe" -File)) {
            foreach ($dep in (Get-ImportedDlls $binary.FullName $Objdump)) {
                $target = Join-Path $DistPath $dep
                if (Test-Path $target) { continue }
                foreach ($dir in $SearchDirs) {
                    if (-not $dir) { continue }
                    $source = Join-Path $dir $dep
                    if (Test-Path $source) {
                        Copy-Item $source -Destination $target -Force
                        $copied += $dep
                        $changed = $true
                        break
                    }
                }
            }
        }
        if (-not $changed) { break }
    }
    if ($copied.Count -gt 0) {
        Write-Ok ("Runtime extra copiado: " + (($copied | Sort-Object -Unique) -join ", "))
    } else {
        Write-Ok "Nenhuma DLL runtime pendente."
    }
}

# ==============================================================================
# EXECUCAO
# ==============================================================================
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  DRAW: Build e Pacote Portatil Windows (x64)" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan

Write-Step "[1/8] Resolvendo Qt, compilador e ferramentas..."

$QtRoot = Resolve-QtRoot
if (-not $QtRoot) {
    if ($QtDir) {
        Stop-WithError "O caminho informado em -QtDir nao e um kit Qt valido: $QtDir" @(
            "Faltou encontrar '$QtDir\lib\cmake\Qt6\Qt6Config.cmake'.",
            "Aponte para o prefixo do kit, nao para 'bin' nem 'lib': -QtDir `"C:\Qt\6.9.1\mingw_64`"",
            "No Qt Creator: Preferences > Kits > Qt Versions mostra o prefixo instalado."
        )
    }
    Stop-WithError "Qt 6 nao foi encontrado." @(
        "Informe o caminho do kit: -QtDir `"C:\Qt\6.9.1\mingw_64`"",
        "Ou defina a variavel de ambiente QT_DIR.",
        "No Qt Creator: Preferences > Kits > Qt Versions mostra o prefixo instalado."
    )
}
Write-Ok "Qt: $QtRoot"

$isMingwKit = (Split-Path $QtRoot -Leaf) -like "mingw*"
$isMsvcKit = (Split-Path $QtRoot -Leaf) -like "msvc*"

$ToolchainBin = $null
$CompilerPath = $null
if ($isMingwKit) {
    $ToolchainBin = Resolve-MingwBin $QtRoot
    if (-not $ToolchainBin) {
        Stop-WithError "Kit MinGW detectado, mas o compilador g++ nao foi localizado." @(
            "Instale o componente MinGW no Qt Maintenance Tool (Tools > MinGW).",
            "Ou passe um kit MSVC: -QtDir `"C:\Qt\<versao>\msvc2022_64`""
        )
    }
    $CompilerPath = Join-Path $ToolchainBin "g++.exe"
    $ToolchainBin = (Resolve-Path $ToolchainBin).Path
    Write-Ok "Compilador: $CompilerPath"
} elseif ($isMsvcKit) {
    if (-not (Get-Command "cl.exe" -ErrorAction SilentlyContinue)) {
        if (-not (Import-MsvcEnvironment)) {
            Stop-WithError "Kit MSVC detectado, mas o ambiente do Visual Studio nao pode ser carregado." @(
                "Abra o 'x64 Native Tools Command Prompt for VS 2022' e rode o script nele.",
                "Ou use o kit MinGW: -QtDir `"C:\Qt\<versao>\mingw_64`""
            )
        }
    }
    $cl = Get-Command "cl.exe" -ErrorAction SilentlyContinue
    $CompilerPath = $cl.Source
    Write-Ok "Compilador: $CompilerPath (MSVC)"
} else {
    Stop-WithError "Kit Qt nao reconhecido: $(Split-Path $QtRoot -Leaf)" @(
        "Use um kit desktop: mingw_64 ou msvc2022_64."
    )
}

# PATH: Qt primeiro, depois a toolchain. Cada caminho montado com Join-Path e
# parenteses explicitos — ", " tem precedencia sobre "+" em PowerShell e
# "$a + 'x', $b" viraria concatenacao de array.
$pathEntries = New-Object System.Collections.Generic.List[string]
$pathEntries.Add((Join-Path $QtRoot "bin"))
if ($ToolchainBin) { $pathEntries.Add($ToolchainBin) }
# Qt Tools fica ao lado do prefixo Qt: C:\Qt\6.9.1\mingw_64 -> C:\Qt\Tools
$qtToolsRoot = Join-Path (Split-Path (Split-Path $QtRoot -Parent) -Parent) "Tools"
if (Test-Path $qtToolsRoot) { $pathEntries.Add($qtToolsRoot) }
if (Test-Path "C:\Qt\Tools\Ninja") { $pathEntries.Add("C:\Qt\Tools\Ninja") }

$pathPrefix = ($pathEntries | Where-Object { Test-Path $_ }) -join ";"
if (-not $pathPrefix) {
    Stop-WithError "Nenhum diretorio de ferramenta valido foi encontrado." @(
        "DIR do Qt: $QtRoot", "DIR da toolchain: $ToolchainBin"
    )
}
$env:PATH = "$pathPrefix;$env:PATH"
Write-Info "PATH efetivo: $pathPrefix"

$CMakeExe = Resolve-CMake
if (-not $CMakeExe) {
    Stop-WithError "CMake nao encontrado." @("Instale CMake ou marque o componente CMake no Qt Maintenance Tool.")
}
Write-Ok "CMake: $CMakeExe"

$NinjaExe = $null
if ($Generator -eq "Ninja") {
    $NinjaExe = Resolve-Ninja
    if (-not $NinjaExe) {
        Stop-WithError "Ninja nao encontrado." @(
            "Instale o Ninja: 'winget install Ninja-build.Ninja'",
            "Ou use '-Generator `"Visual Studio 17 2022`"' (requer MSVC)."
        )
    }
    Write-Ok "Ninja: $NinjaExe"
}

$WindeployQt = Join-Path $QtRoot "bin\windeployqt.exe"
if (-not (Test-Path $WindeployQt)) {
    Stop-WithError "windeployqt.exe nao existe em $QtRoot\bin" @(
        "O kit do Qt esta incompleto; reinstale o componente Qt 6 no Maintenance Tool."
    )
}
Write-Ok "windeployqt: $WindeployQt"

$ProjectVersion = Resolve-ProjectVersion
if (-not $Version) { $Version = $ProjectVersion }
Write-Ok "Versao: $Version"
Write-Ok "Arquitetura alvo: $ArchTarget"

$kitLabel = if ($isMingwKit) { "MinGW" } else { "MSVC" }
$BuildDir = Join-Path $RootDir ("build\Windows_{0}_{1}" -f $kitLabel, $BuildType)

# Nome do ZIP: "DRAW-Windows-x64.zip" e o nome consumido pelo workflow do GitHub.
# O alvo de arquitetura entra no nome quando nao e o 'standard', para nao
# confundir um pacote SSE2 com um AVX2 na hora de publicar.
$zipFileName = $ZipName
$archSuffix = if ($ArchTarget -ne "standard") { "-$ArchTarget" } else { "" }
if ($PSBoundParameters.ContainsKey("Version")) {
    $zipFileName = "DRAW-v$Version-Windows-x64$archSuffix.zip"
} elseif ($archSuffix) {
    $zipFileName = "DRAW-Windows-x64$archSuffix.zip"
}
$ZipPath = Join-Path $DistRoot $zipFileName

if ($Clean -and (Test-Path $BuildDir)) {
    Write-Info "Limpando $BuildDir (-Clean)"
    Remove-Item -Recurse -Force $BuildDir -ErrorAction SilentlyContinue
}
Reset-IncompatibleCache $BuildDir $CompilerPath
# Trocar de alvo de arquitetura exige reconfigurar: as flags mudam por diretorio.
if (Test-Path (Join-Path $BuildDir "CMakeCache.txt")) {
    $cachedArch = Select-String -Path (Join-Path $BuildDir "CMakeCache.txt") -Pattern "^DRAW_ARCH_TARGET:" -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($cachedArch) {
        $cachedValue = ($cachedArch.Line -split "=", 2)[1]
        if ($cachedValue -and $cachedValue -ne $ArchTarget) {
            Write-Info "Alvo de arquitetura mudou ($cachedValue -> $ArchTarget): reconfigurando."
            Remove-Item -Recurse -Force (Join-Path $BuildDir "CMakeFiles") -ErrorAction SilentlyContinue
            Remove-Item -Force (Join-Path $BuildDir "CMakeCache.txt") -ErrorAction SilentlyContinue
            Remove-Item -Force (Join-Path $BuildDir "build.ninja") -ErrorAction SilentlyContinue
        }
    }
}

# ------------------------------------------------------------------------------
Write-Step "[2/8] Configurando CMake..."

$prefixPaths = @($QtRoot)
if ($isMingwKit -and $ToolchainBin) {
    $sysroot = Join-Path (Split-Path $ToolchainBin -Parent) "x86_64-w64-mingw32"
    if (Test-Path $sysroot) {
        $prefixPaths += $sysroot
    }
}
$cmakePrefix = ($prefixPaths -join ";")

$cmakeArgs = @(
    "-S", $RootDir,
    "-B", $BuildDir,
    "-G", $Generator,
    "-DCMAKE_BUILD_TYPE=$BuildType",
    "-DCMAKE_PREFIX_PATH=$cmakePrefix",
    "-DDRAW_BUILD_TESTS=OFF",
    "-DDRAW_ENABLE_NATIVE_ARCH=OFF",
    "-DDRAW_ARCH_TARGET=$ArchTarget"
)
# C (third_party/monocypher) e C++ com o mesmo kit: outro gcc no PATH misturaria runtimes.
if ($isMingwKit) {
    $cmakeArgs += "-DCMAKE_C_COMPILER=$(Join-Path $ToolchainBin 'gcc.exe')"
    $cmakeArgs += "-DCMAKE_CXX_COMPILER=$CompilerPath"
}
if ($NinjaExe) { $cmakeArgs += "-DCMAKE_MAKE_PROGRAM=$NinjaExe" }
if ($Generator -like "Visual Studio*") { $cmakeArgs += @("-A", "x64") }

$code = Invoke-Native -FilePath $CMakeExe -Arguments $cmakeArgs -Description "CMake configure"
if ($code -ne 0) {
    Stop-WithError "Falha na configuracao do CMake (exit $code)." @(
        "Rode com -Clean para descartar cache antigo.",
        "Verifique se o kit Qt e o compilador tem o mesmo ABI (mingw com mingw, msvc com msvc)."
    )
}

# ------------------------------------------------------------------------------
Write-Step "[3/8] Compilando DRAW ($BuildType)..."

$buildArgs = @("--build", $BuildDir, "--config", $BuildType, "--parallel")
$code = Invoke-Native -FilePath $CMakeExe -Arguments $buildArgs -Description "CMake build"
if ($code -ne 0) {
    Stop-WithError "Falha na compilacao (exit $code)." @("Veja os erros acima; nenhum pacote foi gerado.")
}

# ------------------------------------------------------------------------------
Write-Step "[4/8] Montando pasta portatil..."

$exe = Get-ChildItem -Path $BuildDir -Filter "DRAW.exe" -Recurse -File -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) {
    Stop-WithError "DRAW.exe nao foi encontrado em $BuildDir." @("A compilacao pode ter falhado parcialmente; rode com -Clean.")
}
Write-Ok "Binario: $($exe.FullName)"

if (Test-Path $DistDir) { Remove-Item -Recurse -Force $DistDir }
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
Copy-Item $exe.FullName -Destination (Join-Path $DistDir "DRAW.exe")
foreach ($notice in @("LICENSE", "packaging\THIRD_PARTY_NOTICES.txt", "Program\resources\fonts\OFL.txt")) {
    Copy-Item (Join-Path $RootDir $notice) -Destination $DistDir
}

# ------------------------------------------------------------------------------
Write-Step "[5/8] Empacotando dependencias Qt (windeployqt)..."

$deployArgs = @(
    "--release",
    "--no-translations",
    "--no-system-d3d-compiler",
    "--no-opengl-sw",
    "--compiler-runtime",
    "--dir", $DistDir,
    (Join-Path $DistDir "DRAW.exe")
)
$code = Invoke-Native -FilePath $WindeployQt -Arguments $deployArgs -Description "windeployqt"
if ($code -ne 0) {
    Stop-WithError "windeployqt falhou (exit $code)." @("Confirme que $WindeployQt corresponde ao kit usado no build.")
}

# windeployqt nao copia libgomp (OpenMP) nem outras DLLs do MinGW nao-Qt.
$objdump = $null
if ($ToolchainBin) {
    $candidate = Join-Path $ToolchainBin "objdump.exe"
    if (Test-Path $candidate) { $objdump = $candidate }
}
$searchDirs = @((Join-Path $QtRoot "bin"))
if ($ToolchainBin) { $searchDirs += $ToolchainBin }
if ($objdump) { $searchDirs += (Split-Path $objdump -Parent) }
Complete-RuntimeClosure -DistPath $DistDir -SearchDirs $searchDirs -Objdump $objdump

# ------------------------------------------------------------------------------
# 5b. Gate de arquitetura: prova que o binario nao excede o alvo pedido
# ------------------------------------------------------------------------------
function Test-InstructionSet([string]$Binary, [string]$Objdump) {
    if (-not $Objdump -or -not (Test-Path $Objdump)) { return $null }
    $dump = & $Objdump -d --no-show-raw-insn $Binary 2>$null
    # Extrai apenas o MNEMONICO da instrucao. Casar texto livre gera falso
    # positivo: "monitor" aparece dentro de "CanvasPerfMonitor".
    $mnemonics = New-Object 'System.Collections.Generic.HashSet[string]'
    foreach ($line in $dump) {
        if ($line -match '^\s*[0-9a-f]+:\s+([a-z][a-z0-9.]*)\s*') {
            [void]$mnemonics.Add($Matches[1])
        }
    }
    # Mnemonicos que so existem a partir de SSE3/SSSE3/SSE4/AVX.
    $sse3 = @("movddup", "movshdup", "movsldup", "addsubps", "addsubpd", "haddps", "haddpd", "lddqu", "monitor", "mwait")
    $ssse3 = @("pshufb", "phaddw", "phaddd", "phaddsw", "phsubw", "pmaddubsw", "pabsb", "pabsw", "pabsd", "palignr", "psignb", "pmulhrsw")
    $sse41 = @("blendvps", "blendvpd", "pblendvb", "ptest", "pmulld", "roundps", "roundpd", "roundss", "roundsd", "pminud", "pmaxud", "pminsb", "pmaxsb", "pinsrb", "pinsrd", "pextrb", "pextrd", "dpps", "dppd", "pmovsxbw", "pmovzxbw")
    $sse42 = @("pcmpgtq", "pcmpestri", "pcmpestrm", "pcmpistri", "pcmpistrm", "crc32", "popcnt")
    # AVX/AVX2 e o que costuma acompanhar x86-64-v3. BMI1/BMI2 e LZCNT entram aqui.
    # Excecao: "tzcnt" NAO entra. O GCC emite tzcnt como alias de "rep bsf", que
    # decodifica igual em CPU sem BMI1; sinalizar isso seria falso positivo.
    $avx = @("vfmadd132ps", "vfmadd213ps", "vfmadd231ps", "vperm2f128", "vpermilps", "vpermilpd",
             "vbroadcastss", "vbroadcastsd", "vzeroupper", "vzeroall", "vmovdqa", "vmovdqu",
             "vpxor", "vpaddd", "vpcmpeqd", "vblendvps", "vroundps", "vextractf128", "vinsertf128",
             "andn", "bextr", "blsi", "blsmsk", "blsr", "lzcnt",
             "bzhi", "mulx", "pdep", "pext", "rorx", "sarx", "shlx", "shrx")

    $found = [ordered]@{}
    foreach ($set in @(@{ N = "SSE3"; P = $sse3 }, @{ N = "SSSE3"; P = $ssse3 },
                       @{ N = "SSE4.1"; P = $sse41 }, @{ N = "SSE4.2"; P = $sse42 },
                       @{ N = "AVX/AVX2"; P = $avx })) {
        $hits = 0
        foreach ($p in $set.P) {
            if ($mnemonics.Contains($p)) { $hits++ }
        }
        $found[$set.N] = $hits
    }
    return $found
}

Write-Step "[6/8] Verificando arquitetura do binario..."

$isaReport = Test-InstructionSet (Join-Path $DistDir "DRAW.exe") $objdump
$allowedAboveBaseline = switch ($ArchTarget) {
    "baseline" { @() }
    "sse4" { @("SSE3", "SSSE3", "SSE4.1", "SSE4.2") }
    default { @("SSE3", "SSSE3", "SSE4.1", "SSE4.2", "AVX/AVX2") }
}
if ($null -eq $isaReport) {
    Write-Info "objdump indisponivel: gate de arquitetura ignorado."
} else {
    $summary = ($isaReport.GetEnumerator() | Where-Object { $_.Value -gt 0 } |
        ForEach-Object { "$($_.Key)=$($_.Value) mnem." }) -join ", "
    if (-not $summary) { $summary = "nenhum mnemônico acima de SSE2" }
    Write-Ok "Instrucoes detectadas: $summary"

    $violations = @()
    foreach ($name in $isaReport.Keys) {
        if ($isaReport[$name] -gt 0 -and $allowedAboveBaseline -notcontains $name) {
            $violations += "$name ($($isaReport[$name]) mnemônicos)"
        }
    }
    if ($violations.Count -gt 0) {
        Stop-WithError "O binario excede o alvo '$ArchTarget': $($violations -join '; ')" @(
            "Um alvo '$ArchTarget' nao pode conter essas instrucoes: em CPU antiga o app morre com instrucao ilegal.",
            "Se a flag -march nao foi aplicada, rode com -Clean para descartar o cache.",
            "Fonte provavel: objeto compilado antes da troca de alvo, ou biblioteca de terceiros compilada com -march mais alto."
        )
    }
    Write-Ok "Gate de arquitetura aprovado para o alvo '$ArchTarget'."
}

# ------------------------------------------------------------------------------
Write-Step "[7/8] Validando o pacote (smoke test com PATH minimo)..."

if ($SkipSmoke) {
    Write-Info "Smoke test ignorado (-SkipSmoke)."
} else {
    $savedPath = $env:PATH
    $savedQpa = $env:QT_QPA_PLATFORM
    $savedPlugin = $env:QT_PLUGIN_PATH
    try {
        # Simula uma maquina sem Qt/MinGW instalados: so o Windows no PATH.
        $env:PATH = "$env:SystemRoot\system32;$env:SystemRoot"
        Remove-Item Env:\QT_QPA_PLATFORM -ErrorAction SilentlyContinue
        Remove-Item Env:\QT_PLUGIN_PATH -ErrorAction SilentlyContinue

        Push-Location $DistDir
        $proc = Start-Process -FilePath ".\DRAW.exe" -ArgumentList "--bench", "small" -PassThru -Wait `
            -RedirectStandardOutput "smoke_out.txt" -RedirectStandardError "smoke_err.txt"
        Pop-Location
    } finally {
        $env:PATH = $savedPath
        if ($savedQpa) { $env:QT_QPA_PLATFORM = $savedQpa }
        if ($savedPlugin) { $env:QT_PLUGIN_PATH = $savedPlugin }
    }

    if ($proc.ExitCode -ne 0) {
        $hex = ""
        try { $hex = "0x{0:X8}" -f ([uint32]($proc.ExitCode -band 0xFFFFFFFF)) } catch { $hex = "" }
        $errText = ""
        if (Test-Path (Join-Path $DistDir "smoke_err.txt")) {
            $errText = (Get-Content (Join-Path $DistDir "smoke_err.txt") -Raw)
        }
        Remove-Item (Join-Path $DistDir "smoke_out.txt"), (Join-Path $DistDir "smoke_err.txt") -ErrorAction SilentlyContinue
        Stop-WithError "O pacote nao executa em ambiente limpo (exit $($proc.ExitCode) $hex)." @(
            "0xC0000135 = DLL ausente: confira o conteudo de $DistDir.",
            "Se houver mensagem abaixo, ela indica o plugin/DLL que faltou: $errText"
        )
    }

    Remove-Item (Join-Path $DistDir "smoke_out.txt"), (Join-Path $DistDir "smoke_err.txt") -ErrorAction SilentlyContinue
    Write-Ok "Binario iniciou e executou --bench small sem Qt/MinGW no PATH."
}

# ------------------------------------------------------------------------------
Write-Step "[8/8] Gerando arquivo ZIP..."

New-Item -ItemType Directory -Force -Path $DistRoot | Out-Null
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }

Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($DistDir, $ZipPath, [System.IO.Compression.CompressionLevel]::Optimal, $true)

$sizeMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 1)
Write-Ok "$ZipPath ($sizeMb MB)"

# ------------------------------------------------------------------------------
Write-Step "Gerando o instalador (Inno Setup)..."

$SetupPath = $ZipPath -replace '\.zip$', '-Setup.exe'
if (Test-Path $SetupPath) { Remove-Item -Force $SetupPath }
$iscc = @(
    $env:DRAW_ISCC,
    (Get-Command "ISCC.exe" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source),
    "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe"
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if ($iscc) {
    $code = Invoke-Native -FilePath $iscc -Arguments @(
        "/Qp", "/DSourceDir=$DistDir", "/DOutputDir=$DistRoot",
        "/DOutputName=$([System.IO.Path]::GetFileNameWithoutExtension($SetupPath))",
        (Join-Path $RootDir "Program\resources\windows\draw_setup.iss")
    )
    if ($code -ne 0 -or -not (Test-Path $SetupPath)) { Stop-WithError "O Inno Setup falhou (exit $code)." }
    Write-Ok "$SetupPath ($([math]::Round((Get-Item $SetupPath).Length / 1MB, 1)) MB)"
} elseif ($Installer) {
    Stop-WithError "Inno Setup 7 nao encontrado (ISCC.exe)." @(
        "Instale de https://jrsoftware.org/isdl.php ou aponte DRAW_ISCC para o ISCC.exe.",
        "Sem -Installer o script gera so o zip."
    )
} else {
    Write-Info "Inno Setup 7 nao encontrado: so o zip foi gerado."
}

# ------------------------------------------------------------------------------
if ($Publish) {
    Write-Step "Publicando release no GitHub..."
    $gh = Get-Command "gh.exe" -ErrorAction SilentlyContinue
    if (-not $gh) {
        Stop-WithError "GitHub CLI (gh) nao encontrado; pacote gerado mas nao publicado." @(
            "Instale com: winget install GitHub.cli",
            "Depois: gh auth login",
            "Ou publique manualmente o arquivo $ZipPath"
        )
    }
    $tag = "v$Version"
    $assets = @($ZipPath, $SetupPath) | Where-Object { Test-Path $_ }
    & $gh.Source release view $tag *> $null
    if ($LASTEXITCODE -eq 0) {
        Write-Info "Release $tag ja existe; enviando/atualizando asset."
        $code = Invoke-Native -FilePath $gh.Source -Arguments (@("release", "upload", $tag) + $assets + "--clobber")
    } else {
        $notes = "DRAW v$Version - pacote portatil Windows x64 (Qt $((Split-Path (Split-Path $QtRoot -Parent) -Leaf)) empacotado)."
        $code = Invoke-Native -FilePath $gh.Source -Arguments (@(
            "release", "create", $tag,
            "--title", "DRAW v$Version",
            "--notes", $notes
        ) + $assets)
    }
    if ($code -ne 0) { Stop-WithError "Falha ao publicar a release (exit $code)." }
    Write-Ok "Release $tag publicada."
}

Write-Host ""
Write-Host "============================================================" -ForegroundColor Green
Write-Host "  SUCESSO: pacote portatil gerado" -ForegroundColor Green
Write-Host "  Pasta: $DistDir" -ForegroundColor Green
Write-Host "  Zip:   $ZipPath" -ForegroundColor Green
if (Test-Path $SetupPath) { Write-Host "  Setup: $SetupPath" -ForegroundColor Green }
Write-Host "============================================================" -ForegroundColor Green
