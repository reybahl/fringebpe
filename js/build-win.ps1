# Run in a Visual Studio x64 developer shell. Pin the import library and
# headers to the same LTS version as the release's Node-API tests.
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
New-Item -ItemType Directory -Force js/build | Out-Null
$dist = 'https://nodejs.org/dist/v22.23.4'
function Get-NodeBuildFile([string]$name, [string]$destination, [string]$hash) {
  Invoke-WebRequest "$dist/$name" -OutFile $destination
  if ((Get-FileHash $destination -Algorithm SHA256).Hash -ne $hash) {
    throw "Unexpected SHA-256 digest for $name"
  }
}
Get-NodeBuildFile 'node-v22.23.4-headers.tar.gz' 'js/build/headers.tgz' 'dc4028dc105e27e5295119dd9da076fca71d5216113e097813f0fb30f59241a5'
Get-NodeBuildFile 'win-x64/node.lib' 'js/build/node.lib' 'c243185f2347870cadb637c909bf123fc703dc65dbfa769b17ec45a4b661d782'
tar -xzf js/build/headers.tgz -C js/build
if ($LASTEXITCODE -ne 0) { throw 'Cannot unpack Node headers' }
cl /nologo /std:c11 /O2 /MT /LD /utf-8 /DASCII_DISPATCH /Dadvance=fringebpe_advance /Ijs/build/node-v22.23.4/include/node js/addon.c bpe.c /link js/build/node.lib /OUT:js/build/fringe.node
if ($LASTEXITCODE -ne 0) { throw 'Native addon build failed' }
