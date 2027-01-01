# Copia a la consola la version con Pitaya, en su propia carpeta (biznagaskyward-pitaya).
# No toca biznagaskyward ni biznagaskyward-switch.
#   cd C:\biznaga-skyward-pitaya
#   powershell -ExecutionPolicy Bypass -File scripts\desplegar_pitaya.ps1
#   ... -Registro                 trae el registro de la ultima partida y ensena lo importante
#   ... -Medir                    enciende la medicion del dibujo (docs/DIBUJO.md); -SinMedir la apaga
#   ... -Ports K:\roms\ports     microSD en un lector
#   ... -Quitar                   borra solo lo de esta version, tambien su copia de la partida
#   ... -UsarSesion               usa la sesion de Samba ya abierta
param(
  [string]$Ports = "\\KNULLI\share\roms\ports",
  [string]$Usuario = "root",
  [switch]$Registro,
  [switch]$Quitar,
  [switch]$Medir,
  [switch]$SinMedir,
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
$dst = Join-Path $Ports "biznagaskyward-pitaya"
$jugar = "Biznaga Pitaya.sh"
$s = "$raiz\salida-pitaya"
if ($Quitar) {
  if (Test-Path "$Ports\$jugar") { Remove-Item -LiteralPath "$Ports\$jugar" -Force }
  if (Test-Path $dst) { Remove-Item -LiteralPath $dst -Recurse -Force }
  Write-Host "Quitada la version con Pitaya. Lo demas sigue como estaba."
  return
}
if ($Medir -or $SinMedir) {
  $env1 = "$dst\env.txt"
  if (-not (Test-Path $env1)) { throw "Falta $env1. Abre Biznaga Pitaya una vez en la consola y repite." }
  $lineas = @(Get-Content $env1 -Encoding UTF8 | Where-Object { $_ -notmatch '^(BIZNAGA_BANCO|BIZNAGA_GLITCH|BIZNAGA_SONDA)=' })
  $lineas += "BIZNAGA_GLITCH=0"
  if ($Medir) { $lineas += "BIZNAGA_BANCO=1" }
  [IO.File]::WriteAllText($env1, (($lineas -join "`n") + "`n"), (New-Object Text.UTF8Encoding $false))
  if ($Medir) { Write-Host "Medicion encendida. Juega, quedate quieto dos minutos, sal y usa -Registro." } else { Write-Host "Medicion apagada." }
  return
}
if ($Registro) {
  if (-not (Test-Path "$dst\launcher.log")) { throw "Todavia no hay registro: abre Biznaga Pitaya en la consola" }
  New-Item -ItemType Directory -Force $s | Out-Null
  Copy-Item "$dst\launcher.log" "$s\launcher.log" -Force
  if (Test-Path "$dst\cuadro.txt") { Copy-Item "$dst\cuadro.txt" "$s\cuadro.txt" -Force; Write-Host "Cuadro mas cargado en $s\cuadro.txt" }
  Write-Host "Registro completo en $s\launcher.log`n"
  Get-Content "$s\launcher.log" -Encoding UTF8 | Select-String -Pattern "\[pitaya\]|\[banco\]|ERROR|FATAL|salida:" | Select-Object -First 110 | ForEach-Object { $_.Line }
  Write-Host "`n--- final ---"
  Get-Content "$s\launcher.log" -Encoding UTF8 -Tail 12
  return
}
if (-not (Test-Path "$s\biznagaskyward")) { throw "Falta compilar. Antes: wsl bash scripts/construir_pitaya.sh SOUE01" }
$juego = (Get-Content "$s\juego.txt" -TotalCount 1).Trim()
if (-not (Test-Path "$Ports\biznagaskyward\juego.txt")) { throw "No encuentro la instalacion normal en $Ports\biznagaskyward" }
if ((Get-Content "$Ports\biznagaskyward\juego.txt" -TotalCount 1).Trim() -ne $juego) { throw "La instalacion normal no es $juego" }
New-Item -ItemType Directory -Force $dst | Out-Null
Copy-Item -LiteralPath "$s\biznagaskyward" -Destination "$dst\biznagaskyward.nuevo" -Force
if ((Get-FileHash "$s\biznagaskyward").Hash -ne (Get-FileHash "$dst\biznagaskyward.nuevo").Hash) { throw "La copia del ejecutable llego mal. Repite." }
Move-Item -LiteralPath "$dst\biznagaskyward.nuevo" -Destination "$dst\biznagaskyward" -Force
foreach ($x in "simbolos.txt", "dsp_coef.bin", "cacert.pem", "juego.txt", "efectos.txt", "wii_bootstrap", "ayuda-mpls") {
  if (Test-Path "$s\$x") { Copy-Item "$s\$x" $dst -Recurse -Force }
}
foreach ($x in "configurar.sh", "gpu.sh", "Config.plantilla.toml", "env.ejemplo.txt") { Copy-Item "$raiz\port\biznagaskyward\$x" $dst -Force }
Copy-Item "$raiz\port\Biznaga Skyward.sh" "$dst\lanzador.sh" -Force
Copy-Item "$raiz\port\pitaya\jugar.sh" $dst -Force
Copy-Item "$raiz\port\pitaya\$jugar" $Ports -Force
Write-Host "`nListo. En la consola actualiza la lista de juegos y abre: $jugar"
Write-Host "Despues: powershell -ExecutionPolicy Bypass -File scripts\desplegar_pitaya.ps1 -Registro"
