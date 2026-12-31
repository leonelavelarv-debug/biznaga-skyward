# Copia la rama de los controles de Switch HD a la consola, en su propia carpeta
# (biznagaskyward-switch). No toca biznagaskyward ni la prueba de velocidad.
#   cd C:\biznaga-skyward-switch
#   powershell -ExecutionPolicy Bypass -File scripts\desplegar_switch.ps1
#   ... -Ports K:\roms\ports     microSD en un lector
#   ... -SoloJugar                sin la prueba A/B (no hace falta la version A)
#   ... -Quitar                   borra solo lo de esta rama, tambien su copia de la partida
#   ... -UsarSesion               usa la sesion de Samba ya abierta
param(
  [string]$Ports = "\\KNULLI\share\roms\ports",
  [string]$BaseA = "",
  [string]$Usuario = "root",
  [switch]$SoloJugar,
  [switch]$Quitar,
  [switch]$UsarSesion
)
$ErrorActionPreference = "Stop"
$raiz = Split-Path -Parent $PSScriptRoot
if (!$BaseA) { $BaseA = Join-Path (Split-Path -Parent $raiz) "biznaga-skyward-h700-pgo\salida-exp\A" }
if (!$UsarSesion -and -not (Test-Path $Ports -ErrorAction SilentlyContinue) -and $Ports -match '^(\\\\[^\\]+\\[^\\]+)(?:\\|$)') {
  Write-Host "Acceso a $($Matches[1]) como $Usuario. Escribe la clave de KNULLI."
  net.exe use $Matches[1] '*' "/user:$Usuario" /persistent:no
  if ($LASTEXITCODE -ne 0) { throw "No se pudo entrar. Si ya tienes una sesion abierta usa -UsarSesion." }
}
if (-not (Test-Path $Ports)) { throw "No existe $Ports" }
$dst = Join-Path $Ports "biznagaskyward-switch"
$jugar = "Biznaga Switch.sh"
$prueba = "Biznaga Switch 1 grabar entrada.sh", "Biznaga Switch 2 prueba automatica.sh"
if ($Quitar) {
  foreach ($e in @($jugar) + $prueba) { if (Test-Path "$Ports\$e") { Remove-Item -LiteralPath "$Ports\$e" -Force } }
  if (Test-Path $dst) { Remove-Item -LiteralPath $dst -Recurse -Force }
  Write-Host "Quitada la rama. Biznaga Skyward y su partida siguen como estaban."
  return
}
$s = "$raiz\salida-switch"
if (-not (Test-Path "$s\biznagaskyward")) { throw "Falta compilar. Antes: wsl bash scripts/construir_switch.sh SOUE01" }
$juego = (Get-Content "$s\juego.txt" -TotalCount 1).Trim()
if (-not (Test-Path "$Ports\biznagaskyward\juego.txt")) { throw "No encuentro la instalacion normal en $Ports\biznagaskyward" }
if ((Get-Content "$Ports\biznagaskyward\juego.txt" -TotalCount 1).Trim() -ne $juego) { throw "La instalacion normal no es $juego" }
function Copiar-Entero([string]$de, [string]$a) {
  Copy-Item -LiteralPath $de -Destination "$a.nuevo" -Force
  if ((Get-FileHash $de).Hash -ne (Get-FileHash "$a.nuevo").Hash) { throw "La copia de $de llego mal. Repite." }
  Move-Item -LiteralPath "$a.nuevo" -Destination $a -Force
}
function Copiar-Resto([string]$a) {
  foreach ($x in "dsp_coef.bin", "cacert.pem", "juego.txt", "efectos.txt", "wii_bootstrap", "ayuda-mpls") {
    if (Test-Path "$s\$x") { Copy-Item "$s\$x" $a -Recurse -Force }
  }
  foreach ($x in "configurar.sh", "gpu.sh", "Config.plantilla.toml") { Copy-Item "$raiz\port\biznagaskyward\$x" $a -Force }
  Copy-Item "$raiz\port\Biznaga Skyward.sh" "$a\lanzador.sh" -Force
}
New-Item -ItemType Directory -Force $dst | Out-Null
Copiar-Entero "$s\biznagaskyward" "$dst\biznagaskyward"
if (Test-Path "$s\simbolos.txt") { Copy-Item "$s\simbolos.txt" $dst -Force }
Copiar-Resto $dst
Copy-Item "$raiz\port\biznagaskyward\env.ejemplo.txt" $dst -Force
Copy-Item "$raiz\port\switch\jugar.sh" $dst -Force
Copy-Item "$raiz\port\switch\$jugar" $Ports -Force
$listas = @($jugar)
$hayA = (Test-Path "$BaseA\biznagaskyward") -and (Test-Path "$BaseA\construir.txt") -and (Select-String -Path "$BaseA\construir.txt" -Pattern "0\.2\.23, variante A-normal" -Quiet)
if ($SoloJugar) { Write-Host "Sin la prueba A/B, como pediste." }
elseif (!$hayA -or $juego -ne "SOUE01") {
  Write-Host "AVISO: no encuentro la version A (0.2.23) en $BaseA. Puedes jugar, pero no comparar la velocidad."
  Write-Host "Para tenerla: en C:\biznaga-skyward-h700-pgo, wsl bash scripts/experimento.sh SOUE01 A"
} else {
  $p = "$dst\prueba"
  New-Item -ItemType Directory -Force $p | Out-Null
  Copiar-Entero "$BaseA\biznagaskyward" "$p\biznagaskyward.A"
  if (Test-Path "$BaseA\simbolos.txt") { Copy-Item "$BaseA\simbolos.txt" "$p\simbolos.A.txt" -Force }
  Copiar-Resto $p
  foreach ($x in "correr.sh", "serie.sh", "env.prueba.txt") { Copy-Item "$raiz\port\switch\$x" $p -Force }
  foreach ($e in $prueba) { Copy-Item "$raiz\port\switch\$e" $Ports -Force }
  $listas += $prueba
}
Write-Host "`nListo. En la consola actualiza la lista de juegos. Las entradas nuevas:"
$listas | ForEach-Object { Write-Host "  $_" }
