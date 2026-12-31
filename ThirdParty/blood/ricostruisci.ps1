# Rifa' suono.lib da suono\*.blood: serve solo se si cambia quel codice, per compilare il programma basta la .lib.
# Su Windows Blood fa solo DLL: il linker salva i pezzi che ha ricevuto e se ne fa una libreria.
# -Blood: cartella di blood.exe (0.0.28). -Llvm: cartella di clang.exe, lld-link.exe e llvm-lib.exe (23.1.7).
param([Parameter(Mandatory)][string]$Blood, [Parameter(Mandatory)][string]$Llvm)
$ErrorActionPreference = 'Stop'
$t = "$env:TEMP\suono-$(Get-Random)"
Copy-Item "$PSScriptRoot\suono" $t -Recurse
$env:PATH = "$Llvm;$Blood;$env:PATH"; $env:BLOOD_CC = "$Llvm\clang.exe"; $env:LLD_REPRODUCE = "$t\pezzi.tar"
Push-Location $t
try {
  blood build suono --release --emit cdylib -o suono.dll
  if ($LASTEXITCODE) { throw 'blood build' }
  New-Item -ItemType Directory pezzi | Out-Null
  & "$env:SystemRoot\System32\tar.exe" -xf pezzi.tar -C pezzi
  $o = Get-ChildItem pezzi -Recurse -Filter *.o | Where-Object { $_.FullName -match '\\objs\\' } | Sort-Object Name | ForEach-Object { "`"$($_.FullName)`"" }
  Set-Content pezzi.rsp $o -Encoding ascii
  llvm-lib -nologo "-out:$PSScriptRoot\suono.lib" '@pezzi.rsp'
  if ($LASTEXITCODE) { throw 'llvm-lib' }
} finally { Pop-Location; Remove-Item $t -Recurse -Force }
(Get-Item "$PSScriptRoot\suono.lib").Length
