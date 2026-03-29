param(
  [ValidateSet("memory", "mysql")]
  [string]$Backend = "memory",
  [string]$MysqlHost = "127.0.0.1",
  [int]$MysqlPort = 3306,
  [string]$MysqlDatabase = "dofs_monitoring",
  [string]$MysqlUser = "root",
  [string]$MysqlPassword = "change_me",
  [string]$MysqlClientDll = ""
)

$ErrorActionPreference = "Stop"

$buildRoot = Join-Path $PSScriptRoot "..\build\qt-debug"
$server = Join-Path $buildRoot "src\ingest_server\dofs_ingest_server.exe"
$simulator = Join-Path $buildRoot "src\device_simulator\dofs_device_simulator.exe"
$desktop = Join-Path $buildRoot "src\app_desktop\dofs_app_desktop.exe"

if (-not (Test-Path $server) -or -not (Test-Path $simulator) -or -not (Test-Path $desktop)) {
  throw "Qt build artifacts not found. Run .\scripts\bootstrap.ps1 -EnableQtDesktop first."
}

$serverArgs = @("--store-backend", $Backend)
if ($Backend -eq "mysql") {
  $serverArgs += @(
    "--mysql-host", $MysqlHost,
    "--mysql-port", "$MysqlPort",
    "--mysql-database", $MysqlDatabase,
    "--mysql-user", $MysqlUser,
    "--mysql-password", $MysqlPassword
  )

  if ($MysqlClientDll) {
    $serverArgs += @("--mysql-client-dll", $MysqlClientDll)
  }
}

Write-Host "Starting DOFS Qt demo..."
Write-Host "  backend : $Backend"
Write-Host "  server  : $server"

$serverProcess = Start-Process -FilePath $server -ArgumentList $serverArgs -PassThru
Start-Sleep -Seconds 1
Start-Process -FilePath $simulator -ArgumentList @("--frames", "80") | Out-Null
Start-Process -FilePath $desktop | Out-Null

Write-Host "Server PID: $($serverProcess.Id)"
Write-Host "Simulator and Qt desktop have been started. Stop the server manually after the demo."
