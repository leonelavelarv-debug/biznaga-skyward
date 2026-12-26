# Copia Biznaga Skyward a la consola (Samba o microSD) desde Windows.
#   cd C:\biznaga-skyward
#   powershell -ExecutionPolicy Bypass -File scripts\desplegar.ps1
#   ... -Ports K:\roms\ports            microSD en un lector
#   ... -Datos C:\juegos\SOUP01\DATA    copia tu disco extraído (el mismo que
#                                       compilaste). Solo hace falta si no está ya en
#                                       biznagaskyward\data o tunaskyward\data
#   ... -UsarSesion                     usa la sesión de Samba ya abierta
param(
  [string]$Ports = "\\KNULLI\share\roms\ports",
  [string]$Datos = "",
  [string]$Usuario = "root",
  [switch]$UsarSesion
)
$ErrorActionPreference = "Stop"
$raiz = Split-Path -Parent $PSScriptRoot
$salida = Join-Path $raiz "salida"
$bin = Join-Path $salida "biznagaskyward"
if (-not (Test-Path -LiteralPath $bin)) { throw "Falta $bin. Compila antes con: wsl bash scripts/construir.sh" }
$juego = "SOUP01"
if (Test-Path "$salida\juego.txt") { $juego = (Get-Content "$salida\juego.txt" -TotalCount 1).Trim() }
function Get-DiscoId([string]$carpeta) {
  $b = Join-Path $carpeta "sys\boot.bin"
  if (-not (Test-Path -LiteralPath $b)) { return "" }
  $h = [IO.File]::OpenRead((Resolve-Path -LiteralPath $b).ProviderPath)
  try { $x = New-Object byte[] 6; [void]$h.Read($x, 0, 6) } finally { $h.Dispose() }
  return [Text.Encoding]::ASCII.GetString($x)
}
Write-Host "Ejecutable para el disco $juego"
# Si Windows ya tiene una sesion con la consola se usa esa (pedir otra da el error 1219).
if (!$UsarSesion -and -not (Test-Path $Ports -ErrorAction SilentlyContinue) -and $Ports -match '^(\\\\[^\\]+\\[^\\]+)(?:\\|$)') {
  Write-Host "Acceso a $($Matches[1]) como $Usuario. Escribe la clave de KNULLI."
  net.exe use $Matches[1] '*' "/user:$Usuario" /persistent:no
  if ($LASTEXITCODE -ne 0) { throw "No se pudo entrar. Si ya tienes una sesion abierta usa -UsarSesion." }
}
if (-not (Test-Path $Ports)) { throw "No existe $Ports" }
$dst = Join-Path $Ports "biznagaskyward"
New-Item -ItemType Directory -Force $dst | Out-Null
if ($Datos) {
  foreach ($f in "sys\boot.bin", "sys\main.dol", "files\rels.arc") {
    if (-not (Test-Path -LiteralPath (Join-Path $Datos $f))) { throw "Falta $f en $Datos (debe ser la carpeta DATA)" }
  }
  $id = Get-DiscoId $Datos
  if ($id -ne $juego) { throw "$Datos es el disco $id y el ejecutable es para $juego" }
  $previo = Get-DiscoId "$dst\data"
  if ($previo -and $previo -ne $juego) {
    if (Test-Path "$dst\data.$previo") { throw "Ya existe $dst\data.$previo. Borra o mueve una de las dos copias y repite." }
    Rename-Item "$dst\data" "data.$previo"
    Write-Host "El disco $previo quedo en data.$previo (puedes borrarlo si no lo usas)."
  }
  robocopy $Datos "$dst\data" /E /Z /COPY:D /NODCOPY /R:3 /W:5 /NFL /NDL | Out-Host
  if ($LASTEXITCODE -ge 8) { throw "Robocopy fallo con codigo $LASTEXITCODE" }
} elseif ((Get-DiscoId "$dst\data") -ne $juego -and (Get-DiscoId "$Ports\tunaskyward\data") -ne $juego) {
  throw "El disco $juego no esta en la consola. Repite con -Datos C:\juegos\$juego\DATA"
}
# Primero a un nombre temporal: un corte no deja un ejecutable a medias.
Copy-Item -LiteralPath $bin -Destination "$dst\biznagaskyward.nuevo" -Force
if ((Get-FileHash $bin).Hash -ne (Get-FileHash "$dst\biznagaskyward.nuevo").Hash) { throw "La copia llego dañada. Repite." }
Move-Item -LiteralPath "$dst\biznagaskyward.nuevo" -Destination "$dst\biznagaskyward" -Force
foreach ($x in "dsp_coef.bin", "cacert.pem", "juego.txt", "efectos.txt", "simbolos.txt", "wii_bootstrap", "ayuda-mpls") {
  if (Test-Path "$salida\$x") { Copy-Item "$salida\$x" $dst -Recurse -Force }
}
foreach ($x in "configurar.sh", "gpu.sh", "Config.plantilla.toml", "env.ejemplo.txt", "perfiles") {
  Copy-Item "$raiz\port\biznagaskyward\$x" $dst -Recurse -Force
}
if (-not (Test-Path "$dst\env.txt")) { Copy-Item "$raiz\port\biznagaskyward\env.ejemplo.txt" "$dst\env.txt" }
Copy-Item "$raiz\port\Biznaga Skyward.sh" $Ports -Force
Write-Host "`nListo. En la consola: actualiza la lista de juegos y abre 'Biznaga Skyward'."
