# Prueba A/B automatica: abre la serie en la consola, espera, recoge, compara y deja un zip.
#   cd C:\biznaga-skyward-h700-pgo
#   powershell -ExecutionPolicy Bypass -File scripts\probar_consola.ps1
#   ... -SoloRecoger              la serie ya termino: solo recoge y compara
#   ... -Consola 192.168.1.50     si KNULLI no responde por su nombre
#   ... -UsarSesion               usa la sesion de Samba ya abierta
# Antes, una vez: desplegar_exp.ps1 y, en la consola, "Biznaga EXP 1 grabar entrada".
param(
  [string]$Consola = "KNULLI",
  [string]$Ports = "",
  [string]$Destino = "C:\registros",
  [string]$Usuario = "root",
  [string]$RutaConsola = "/userdata/roms/ports/Biznaga EXP 2 prueba automatica.sh",
  [int]$MinutosMaximo = 60,
  [switch]$SoloRecoger,
  [switch]$UsarSesion
)
$ErrorActionPreference = "Stop"
if (!$Ports) { $Ports = "\\$Consola\share\roms\ports" }
$raiz = Split-Path -Parent $PSScriptRoot
if (!$UsarSesion -and -not (Test-Path $Ports -ErrorAction SilentlyContinue) -and $Ports -match '^(\\\\[^\\]+\\[^\\]+)(?:\\|$)') {
  Write-Host "Acceso a $($Matches[1]) como $Usuario. Escribe la clave de KNULLI."
  net.exe use $Matches[1] '*' "/user:$Usuario" /persistent:no
  if ($LASTEXITCODE -ne 0) { throw "No se pudo entrar. Si ya tienes una sesion abierta usa -UsarSesion." }
}
$exp = Join-Path $Ports "biznagaskyward-exp"
if (-not (Test-Path "$exp\serie.sh")) { throw "Falta el experimento en la consola. Antes: scripts\desplegar_exp.ps1" }
$ficha = "$exp\ESTADO.txt"
function Leer-Estado {
  try { return ([string](Get-Content -LiteralPath $ficha -TotalCount 1 -ErrorAction Stop)).Trim() } catch { return "" }
}
if (!$SoloRecoger) {
  if (-not (Test-Path "$exp\guion.bin")) { throw "Falta grabar la entrada: abre 'Biznaga EXP 1 grabar entrada' en la consola, una vez." }
  if (Test-Path $ficha) { Remove-Item -LiteralPath $ficha -Force }
  $url = "http://${Consola}:1234"
  try {
    $r = Invoke-WebRequest -UseBasicParsing -TimeoutSec 15 -Uri "$url/runningGame"
    if ([int]$r.StatusCode -ne 201) { throw "ocupada" }
    Invoke-WebRequest -UseBasicParsing -TimeoutSec 120 -Uri "$url/reloadgames" | Out-Null
    Start-Sleep -Seconds 20
    Invoke-WebRequest -UseBasicParsing -TimeoutSec 30 -Uri "$url/launch" -Method Post -ContentType "text/plain" -Body $RutaConsola | Out-Null
    Write-Host "Pedido el arranque a la consola."
  } catch {
    if ("$_" -match "ocupada") { Write-Host "La consola tiene un juego abierto: cierralo." }
    else { Write-Host "La consola no deja abrir juegos por red ($_)." }
  }
  $fin = (Get-Date).AddSeconds(60)
  while (!(Leer-Estado) -and (Get-Date) -lt $fin) { Start-Sleep -Seconds 5 }
  if (!(Leer-Estado)) { Write-Host "No ha arrancado sola. Abre tu 'Biznaga EXP 2 prueba automatica' en la consola; sigo esperando." }
  # Una lectura por minuto, para no molestar a lo que se mide.
  $fin = (Get-Date).AddMinutes($MinutosMaximo); $antes = ""
  while ($true) {
    $e = Leer-Estado
    if ($e -and $e -ne $antes) { Write-Host "$(Get-Date -Format HH:mm)  $e"; $antes = $e }
    if ($e -match '^(LISTO|PARADO)') { break }
    if ((Get-Date) -gt $fin) { Write-Host "Pasaron $MinutosMaximo minutos. Recojo lo que haya."; break }
    Start-Sleep -Seconds 60
  }
}
$fecha = Get-Date -Format yyyyMMdd-HHmmss
$rel = "salida-exp/resultados/$fecha"
$dir = Join-Path $raiz ($rel -replace '/', '\')
New-Item -ItemType Directory -Force $dir, $Destino | Out-Null
foreach ($x in "ESTADO.txt", "registros\*.log") { if (Test-Path "$exp\$x") { Copy-Item "$exp\$x" $dir -Force } }
if (Test-Path "$exp\registros\fallidos") { Copy-Item "$exp\registros\fallidos" $dir -Recurse -Force }
if (Test-Path "$raiz\salida-exp\comparacion.txt") { Copy-Item "$raiz\salida-exp\comparacion.txt" "$dir\compilacion.txt" -Force }
if (@(Get-ChildItem "$dir\*.log").Count -ge 2) {
  Push-Location $raiz
  try { wsl.exe bash -c "python3 plataforma/medir.py comparar $rel/*.log > $rel/veredicto.txt 2>&1; cat $rel/veredicto.txt" } finally { Pop-Location }
} else { Write-Host "No hay partidas suficientes para comparar." }
$zip = Join-Path $Destino "biznaga-resultados.zip"
Compress-Archive -Path "$dir\*" -DestinationPath $zip -Force
Write-Host "`nResultados en $zip"
