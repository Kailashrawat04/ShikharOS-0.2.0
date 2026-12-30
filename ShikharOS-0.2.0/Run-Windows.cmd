@echo off
setlocal
set "ISO=%~dp0release\ShikharOS.iso"
if exist "%~dp0build\ShikharOS.iso" set "ISO=%~dp0build\ShikharOS.iso"
if not exist "%ISO%" goto missing
set "QEMU=%ProgramFiles%\qemu\qemu-system-x86_64.exe"
if exist "%QEMU%" goto boot
set "QEMU=%ProgramW6432%\qemu\qemu-system-x86_64.exe"
if exist "%QEMU%" goto boot
where qemu-system-x86_64.exe >nul 2>&1
if errorlevel 1 goto needqemu
set "QEMU=qemu-system-x86_64.exe"
:boot
pushd "%~dp0" || goto failed
if not exist "data" mkdir "data"
if errorlevel 1 goto diskerror
powershell.exe -NoProfile -NonInteractive -Command "$ErrorActionPreference='Stop'; $d=Get-Item -LiteralPath 'data' -Force; if ($d.Attributes -band [IO.FileAttributes]::ReparsePoint) {exit 1}; $p=Join-Path $d.FullName 'home.raw'; if (-not [IO.File]::Exists($p)) { [IO.File]::Copy((Resolve-Path -LiteralPath 'release\empty.raw').Path,$p,$false) }; $f=Get-Item -LiteralPath $p -Force; if ($f.Length -ne 1048576 -or ($f.Attributes -band [IO.FileAttributes]::ReparsePoint)) {exit 1}"
if errorlevel 1 goto diskerror
set "LAN=-netdev user,id=isolated,restrict=on,ipv6=off -device virtio-net-pci,disable-modern=on,netdev=isolated,mac=52:54:00:53:4b:01"
if /i "%~1"=="--offline" set "LAN="
echo Starting ShikharOS 0.2.0. Saved files live in data\home.raw.
echo Click inside the VM, type desktop and press Enter. Press Ctrl+Alt+G to release input.
"%QEMU%" -name ShikharOS -machine pc -cpu qemu64 -accel tcg -m 256 -smp 1 -boot d -cdrom "%ISO%" -nic none -monitor none -serial none -no-reboot -drive if=none,id=home,format=raw,file=data/home.raw -device virtio-blk-pci,disable-modern=on,drive=home,serial=SHIKHAR-DATA %LAN%
if errorlevel 1 goto vmerror
popd
exit /b 0
:diskerror
echo Could not open the 1 MiB data file. Check folder permissions and release\empty.raw.
popd
goto failed
:vmerror
popd
echo If QEMU has no user networking, try Run-Windows.cmd --offline
goto failed
:missing
echo The ISO is missing. Extract the entire ZIP before running this file.
goto failed
:needqemu
echo QEMU for Windows is required. Install the 64-bit version from
echo https://www.qemu.org/download/#windows
echo Then start Run-Windows.cmd again.
:failed
pause
exit /b 1
