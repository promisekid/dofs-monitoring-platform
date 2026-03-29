param(
  [switch]$EnableQtDesktop,
  [switch]$EnableCuda
)

$ErrorActionPreference = "Stop"

[Console]::InputEncoding = [System.Text.Encoding]::UTF8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$vsRoot = "C:\Program Files\Microsoft Visual Studio\18\Community"
$vcvars = Join-Path $vsRoot "VC\Auxiliary\Build\vcvars64.bat"
$cmake = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

if (-not (Test-Path $vcvars)) {
  throw "未找到 vcvars64.bat: $vcvars"
}

if (-not (Test-Path $cmake)) {
  throw "未找到 cmake.exe: $cmake"
}

function Find-QtRoot {
  $candidates = @()

  if ($env:DOFS_QT_ROOT) {
    $candidates += $env:DOFS_QT_ROOT
  }

  foreach ($base in @("C:\app\Qt", "C:\Qt")) {
    if (-not (Test-Path $base)) {
      continue
    }

    $versions = Get-ChildItem -Path $base -Directory | Sort-Object Name -Descending
    foreach ($version in $versions) {
      $msvcRoot = Join-Path $version.FullName "msvc2022_64"
      if (Test-Path (Join-Path $msvcRoot "lib\cmake\Qt6\Qt6Config.cmake")) {
        $candidates += $msvcRoot
      }
    }
  }

  return ($candidates | Select-Object -Unique | Select-Object -First 1)
}

$command = "`"$vcvars`" && `"$cmake`" -S . -B build\debug -G Ninja -DCMAKE_BUILD_TYPE=Debug"

if ($EnableCuda) {
  $command += " -DDOFS_ENABLE_CUDA=ON"
}

$command += " && `"$cmake`" --build build\debug && ctest --test-dir build\debug --output-on-failure"

if ($EnableQtDesktop) {
  $qtRoot = Find-QtRoot
  if (-not $qtRoot) {
    throw "未找到可用的 Qt MSVC 安装目录，请设置 DOFS_QT_ROOT"
  }

  if (Test-Path "build\qt-debug\CMakeCache.txt") {
    Remove-Item -Recurse -Force "build\qt-debug"
  }

  $command = "`"$vcvars`" && `"$cmake`" -S . -B build\qt-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DDOFS_ENABLE_QT_DESKTOP=ON -DDOFS_QT_ROOT=`"$qtRoot`""
  if ($EnableCuda) {
    $command += " -DDOFS_ENABLE_CUDA=ON"
  }
  $command += " && `"$cmake`" --build build\qt-debug && ctest --test-dir build\qt-debug --output-on-failure"
}

cmd /c $command
