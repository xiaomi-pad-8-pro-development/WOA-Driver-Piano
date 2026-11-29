$ErrorActionPreference = "Stop"
Get-ChildItem "g:\piano-win\cur_cfg\SYSTEM_wcn*" -Force -ErrorAction SilentlyContinue | ForEach-Object {
    attrib -R -H -S $_.FullName
    Remove-Item $_.FullName -Force
}
Copy-Item "g:\piano-win\cur_cfg\SYSTEM_touch" "g:\piano-win\cur_cfg\SYSTEM_wcn" -Force

reg load HKLM\PIANO_SYS "g:\piano-win\cur_cfg\SYSTEM_wcn"
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoWcn7860" /v Type /t REG_DWORD /d 1 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoWcn7860" /v Start /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoWcn7860" /v ErrorControl /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoWcn7860" /v ImagePath /t REG_EXPAND_SZ /d "\SystemRoot\System32\drivers\PianoWcn7860.sys" /f
reg unload HKLM\PIANO_SYS

Write-Host "REGISTERED_PIANO_WCN7860_OK" -ForegroundColor Green
