param(
    [ValidateSet('App', 'Portable')][string]$Mode = 'App',
    [ValidateSet('all', 'build', 'run', 'clean', 'package-only', 'help')]
    [string]$Action = 'all'
)

$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$build = Join-Path $root 'build-mingw-release'
$development = Join-Path $build 'development'
$developmentExe = Join-Path $development 'bin/flameshot.exe'
$cachePath = Join-Path $build 'CMakeCache.txt'
$qtTools = 'D:/Develop/Tools/Qt/Tools'
$defaultCMake = Join-Path $qtTools 'CMake_64/bin/cmake.exe'
$script:toolExitCode = 0

function Invoke-BuildTool([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        $script:toolExitCode = $LASTEXITCODE
        throw "$(Split-Path $Program -Leaf) failed (exit $LASTEXITCODE)."
    }
}

function Read-BuildCache {
    $values = @{}
    if (Test-Path -LiteralPath $cachePath -PathType Leaf) {
        foreach ($line in Get-Content -LiteralPath $cachePath) {
            if ($line -match '^([A-Za-z0-9_]+):[^=]+=(.*)$') {
                $values[$Matches[1]] = $Matches[2]
            }
        }
        if (!$values.CMAKE_HOME_DIRECTORY -or
            [IO.Path]::GetFullPath($values.CMAKE_HOME_DIRECTORY) -ne $root -or
            $values.CMAKE_GENERATOR -ne 'Ninja' -or
            $values.CMAKE_BUILD_TYPE -ne 'Release' -or
            $values.USE_PORTABLE_CONFIG -notin @('ON', 'TRUE', '1')) {
            throw "Expected this checkout's Ninja Release cache with USE_PORTABLE_CONFIG enabled at $cachePath."
        }
    }
    return $values
}

function Assert-LocalDirectory([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if ($item -and (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint))) {
        throw "Expected a regular directory at $Path."
    }
}

function Get-DevelopmentProcesses {
    Get-Process flameshot -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $developmentExe }
}

function Stop-DevelopmentInstances {
    foreach ($process in (Get-DevelopmentProcesses)) {
        if ($process.HasExited) { continue }

        Write-Host "[build] Closing development Flameshot (PID $($process.Id))."
        try {
            if ($process.CloseMainWindow() -and $process.WaitForExit(5000)) { continue }
            if (!$process.HasExited) {
                Write-Host "[build] Stopping development Flameshot (PID $($process.Id))."
                $process.Kill()
            }
        } catch {
            if (!$process.HasExited) { throw }
        }
        if (!$process.WaitForExit(5000)) {
            throw "Development Flameshot (PID $($process.Id)) did not exit."
        }
    }
}

function Start-DevelopmentApp {
    if (!(Test-Path -LiteralPath $developmentExe -PathType Leaf)) {
        throw 'The development executable is missing. Run build_change.bat build first.'
    }
    foreach ($running in (Get-DevelopmentProcesses)) {
        $commandLine = (Get-CimInstance Win32_Process -Filter "ProcessId = $($running.Id)" `
            -Property CommandLine -ErrorAction SilentlyContinue).CommandLine
        # A process with arguments may be a standalone settings or capture window.
        if ($commandLine -match '^\s*(?:"[^"]+"|\S+)\s*$' -and !$running.HasExited) {
            Write-Host "[run] Development Flameshot is already running (PID $($running.Id))."
            return
        }
    }
    Write-Host "[run] $developmentExe"
    $process = Start-Process -FilePath $developmentExe -WorkingDirectory (Split-Path $developmentExe) -PassThru
    if ($process.WaitForExit(1200)) {
        throw "Development Flameshot exited during startup (exit $($process.ExitCode)). Check whether another Flameshot instance is already running."
    }
}

if ($Action -eq 'help') {
    Write-Host @'
build_change.bat [all|build|run|clean]
  all            Incremental build, stage, and start Flameshot in the tray (default).
  build          Incremental build and stage the development executable.
  run            Start Flameshot from the existing development build.
  clean          Rebuild generated targets, stage, and start Flameshot.
  Build commands automatically close existing development instances.

build_portable.bat [all|build|package-only|clean]
  all, build     Incremental build and produce the versioned portable ZIP.
  package-only   Package the existing Release build.
  clean          Rebuild generated targets and package.

Outputs: build-mingw-release/development and build-mingw-release/packages
Overrides: FLAMESHOT_BUILD_JOBS, FLAMESHOT_QT_ROOT and FLAMESHOT_MINGW_ROOT.
Qt and MinGW overrides apply when configuring a new build cache.
'@
    exit 0
}

$lock = $null
try {
    if (($Mode -eq 'App' -and $Action -eq 'package-only') -or
        ($Mode -eq 'Portable' -and $Action -eq 'run')) {
        throw "Action '$Action' is unavailable in $Mode mode. Run the BAT file with help."
    }

    Assert-LocalDirectory $build
    [void][IO.Directory]::CreateDirectory($build)
    try {
        $lock = [IO.File]::Open((Join-Path $build '.build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    } catch [IO.IOException] {
        throw "The build directory is busy: $build. Retry after its build or packaging command finishes."
    }

    if ($Mode -eq 'App') {
        Assert-LocalDirectory $development
        Assert-LocalDirectory (Split-Path $developmentExe)
        if ($Action -eq 'run') {
            Start-DevelopmentApp
            exit 0
        }
    }

    $cache = Read-BuildCache
    $cmake = $cache.CMAKE_COMMAND
    if (!$cmake -or !(Test-Path -LiteralPath $cmake -PathType Leaf)) {
        $cmake = $defaultCMake
        if (!(Test-Path -LiteralPath $cmake -PathType Leaf)) {
            $cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
        }
    }

    $env:TEMP = 'D:/Develop/Temp/Codex/flameshot'
    $env:TMP = $env:TEMP
    [void][IO.Directory]::CreateDirectory($env:TEMP)

    if ($Action -ne 'package-only') {
        $qt = if ($cache.Qt6_DIR) {
            [IO.Path]::GetFullPath((Join-Path $cache.Qt6_DIR '../../..'))
        } elseif ($env:FLAMESHOT_QT_ROOT) {
            $env:FLAMESHOT_QT_ROOT
        } else {
            'D:/Develop/Tools/Qt/6.10.2/mingw_64'
        }
        $mingw = if ($cache.CMAKE_CXX_COMPILER) {
            Split-Path (Split-Path $cache.CMAKE_CXX_COMPILER)
        } elseif ($env:FLAMESHOT_MINGW_ROOT) {
            $env:FLAMESHOT_MINGW_ROOT
        } else {
            Join-Path $qtTools 'mingw1310_64'
        }
        $compiler = Join-Path $mingw 'bin/g++.exe'
        $ninja = if ($cache.CMAKE_MAKE_PROGRAM) { $cache.CMAKE_MAKE_PROGRAM } else {
            Join-Path $qtTools 'Ninja/ninja.exe'
        }
        foreach ($tool in @($compiler, $ninja, (Join-Path $qt 'bin/windeployqt.exe'))) {
            if (!(Test-Path -LiteralPath $tool -PathType Leaf)) {
                throw "Missing build tool: $tool"
            }
        }
        $env:PATH = "$(Join-Path $qt 'bin');$(Join-Path $mingw 'bin');$env:PATH"

        $jobs = [Math]::Min(8, [Environment]::ProcessorCount)
        if ($env:FLAMESHOT_BUILD_JOBS -and
            (![int]::TryParse($env:FLAMESHOT_BUILD_JOBS, [ref]$jobs) -or $jobs -lt 1)) {
            throw 'FLAMESHOT_BUILD_JOBS must be a positive integer.'
        }

        Assert-LocalDirectory (Join-Path $build 'windeployqt_stuff')
        if ($cache.Count -eq 0) {
            Invoke-BuildTool $cmake @('-S', $root, '-B', $build, '-G', 'Ninja',
                '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_MAKE_PROGRAM=$ninja",
                "-DCMAKE_CXX_COMPILER=$compiler", "-DCMAKE_PREFIX_PATH=$qt",
                '-DUSE_PORTABLE_CONFIG=ON', '-DFETCHCONTENT_UPDATES_DISCONNECTED=ON')
        }

        $buildArguments = @('--build', $build, '--config', 'Release', '--parallel', "$jobs")
        if ($Action -eq 'clean') { $buildArguments += '--clean-first' }
        if ($Mode -eq 'App') { Stop-DevelopmentInstances }
        Invoke-BuildTool $cmake $buildArguments
    }

    if ($Mode -eq 'Portable') {
        $cpack = Join-Path (Split-Path $cmake) 'cpack.exe'
        $cpackConfig = Join-Path $build 'CPackConfig.cmake'
        foreach ($required in @($cpack, $cpackConfig, (Join-Path $build 'src/flameshot.exe'),
                (Join-Path $build 'src/flameshot-cli.exe'),
                (Join-Path $build 'windeployqt_stuff/platforms/qwindows.dll'))) {
            if (!(Test-Path -LiteralPath $required -PathType Leaf)) {
                throw "Portable packaging requires $required. Run build_portable.bat build first."
            }
        }
        $packages = Join-Path $build 'packages'
        Assert-LocalDirectory $packages
        Assert-LocalDirectory (Join-Path $packages '_CPack_Packages')
        Invoke-BuildTool $cpack @('--config', $cpackConfig, '-G', 'ZIP', '-C', 'Release', '-B', $packages)
    } else {
        Invoke-BuildTool $cmake @('--install', $build, '--config', 'Release', '--prefix', $development)
        $developmentConfig = Join-Path (Split-Path $developmentExe) 'flameshot.ini'
        if (!(Test-Path -LiteralPath $developmentConfig)) {
            @('[General]', 'ignorePrntScrForcesSnipping=true', 'checkForUpdates=false') |
                Set-Content -LiteralPath $developmentConfig -Encoding ASCII
        }
        Write-Host "[development] $developmentExe"
        if ($Action -in @('all', 'clean')) { Start-DevelopmentApp }
    }
    exit 0
} catch {
    Write-Host "[error] $($_.Exception.Message)" -ForegroundColor Red
    if ($script:toolExitCode -ne 0) { exit $script:toolExitCode }
    exit 1
} finally {
    if ($lock) { $lock.Dispose() }
}
