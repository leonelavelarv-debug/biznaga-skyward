# Copia el experimento de velocidad a la consola, en su propia carpeta. No toca biznagaskyward.
#   cd C:\biznaga-skyward-h700-pgo
#   powershell -ExecutionPolicy Bypass -File scripts\desplegar_exp.ps1
#   ... -Ports K:\roms\ports     microSD en un lector
#   ... -Traer C:\registros       copia los registros de la consola a esa carpeta y termina
#   ... -Quitar                   borra solo lo del experimento
#   ... -UsarSesion               usa la sesion de Samba ya abierta
param(
  [string]$Ports = "\\KNULLI\share\roms\ports",
  [string]$Traer = "",
  [string]$Usuario = "root",
  [switch]$Quitar,
  [switch]$UsarSesion
)
$ErrorActionPreference = "Stop"
$raiz = Split-Path -Parent $PSScriptRoot
if (!$UsarSesion -and -not (Test-Path $Ports -ErrorAction SilentlyContinue) -and $Ports -match '^(\\\\[^\\]+\\[^\\]+)(?:\\|$)') {
  Write-Host "Acceso a $($Matches[1]) como $Usuario. Escribe la clave de KNULLI."
  net.exe use $Matches[1] '*' "/user:$Usuario" /persistent:no
  if ($LASTEXITCODE -ne 0) { throw "No se pudo entrar. Si ya tienes una sesion abierta usa -UsarSesion." }
}
if (-not (Test-Path $Ports)) { throw "No existe $Ports" }
$dst = Join-Path $Ports "biznagaskyward-exp"
$entradas = "Biznaga EXP A actual.sh", "Biznaga EXP B direcciones.sh", "Biznaga EXP 1 grabar entrada.sh", "Biznaga EXP 2 prueba automatica.sh"
$viejas = "Biznaga EXP B paginas 4K.sh", "Biznaga EXP B decimales.sh"   # de pruebas anteriores
if ($Traer) {
  if (-not (Test-Path "$dst\registros")) { throw "Todavia no hay registros en $dst" }
  New-Item -ItemType Directory -Force $Traer | Out-Null
  Copy-Item "$dst\registros\*" $Traer -Force
  if (Test-Path "$raiz\salida-exp\comparacion.txt") { Copy-Item "$raiz\salida-exp\comparacion.txt" $Traer -Force }
  Write-Host "Registros en $Traer"
  return
}
if ($Quitar) {
  foreach ($e in $entradas + $viejas) { if (Test-Path "$Ports\$e") { Remove-Item -LiteralPath "$Ports\$e" -Force } }
  if (Test-Path $dst) { Remove-Item -LiteralPath $dst -Recurse -Force }
  Write-Host "Quitado el experimento. Biznaga Skyward sigue como estaba."
  return
}
if (-not (Test-Path "$Ports\biznagaskyward\juego.txt")) { throw "No encuentro la instalacion normal en $Ports\biznagaskyward" }
if ((Get-Content "$Ports\biznagaskyward\juego.txt" -TotalCount 1).Trim() -ne "SOUE01") { throw "La instalacion normal no es SOUE01" }
foreach ($v in "A", "B") {
  if (-not (Test-Path "$raiz\salida-exp\$v\biznagaskyward")) { throw "Falta la variante $v. Antes: wsl bash scripts/experimento.sh SOUE01" }
}
New-Item -ItemType Directory -Force $dst | Out-Null
foreach ($v in "A", "B") {
  $s = "$raiz\salida-exp\$v"
  Copy-Item -LiteralPath "$s\biznagaskyward" -Destination "$dst\biznagaskyward.nuevo" -Force
  if ((Get-FileHash "$s\biznagaskyward").Hash -ne (Get-FileHash "$dst\biznagaskyward.nuevo").Hash) { throw "La copia de $v llego mal. Repite." }
  Move-Item -LiteralPath "$dst\biznagaskyward.nuevo" -Destination "$dst\biznagaskyward.$v" -Force
  if (Test-Path "$s\simbolos.txt") { Copy-Item "$s\simbolos.txt" "$dst\simbolos.$v.txt" -Force }
}
foreach ($x in "dsp_coef.bin", "cacert.pem", "juego.txt", "efectos.txt", "wii_bootstrap", "ayuda-mpls") {
  if (Test-Path "$raiz\salida-exp\B\$x") { Copy-Item "$raiz\salida-exp\B\$x" $dst -Recurse -Force }
}
foreach ($x in "configurar.sh", "gpu.sh", "Config.plantilla.toml", "perfiles") { Copy-Item "$raiz\port\biznagaskyward\$x" $dst -Recurse -Force }
Copy-Item "$raiz\port\experimento\correr.sh" $dst -Force
Copy-Item "$raiz\port\experimento\serie.sh" $dst -Force
Copy-Item "$raiz\port\experimento\env.experimento.txt" $dst -Force
Copy-Item "$raiz\port\Biznaga Skyward.sh" "$dst\lanzador.sh" -Force
foreach ($e in $viejas) { if (Test-Path "$Ports\$e") { Remove-Item -LiteralPath "$Ports\$e" -Force } }
foreach ($e in $entradas) { Copy-Item "$raiz\port\experimento\$e" $Ports -Force }
Write-Host "`nListo. En la consola actualiza la lista de juegos. Las cuatro entradas del experimento:"
$entradas | ForEach-Object { Write-Host "  $_" }
