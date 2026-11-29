$ErrorActionPreference = "Stop"
Get-ChildItem "g:\piano-win\cur_cfg\*_touch*" -Force -ErrorAction SilentlyContinue | ForEach-Object {
    attrib -R -H -S $_.FullName
    Remove-Item $_.FullName -Force
}
Copy-Item "g:\piano-win\cur_cfg\SYSTEM" "g:\piano-win\cur_cfg\SYSTEM_touch" -Force
Copy-Item "g:\piano-win\cur_cfg\SYSTEM.LOG1" "g:\piano-win\cur_cfg\SYSTEM_touch.LOG1" -Force
Copy-Item "g:\piano-win\cur_cfg\SYSTEM.LOG2" "g:\piano-win\cur_cfg\SYSTEM_touch.LOG2" -Force
Copy-Item "g:\piano-win\cur_cfg\SOFTWARE" "g:\piano-win\cur_cfg\SOFTWARE_touch" -Force
Copy-Item "g:\piano-win\cur_cfg\SOFTWARE.LOG1" "g:\piano-win\cur_cfg\SOFTWARE_touch.LOG1" -Force
Copy-Item "g:\piano-win\cur_cfg\SOFTWARE.LOG2" "g:\piano-win\cur_cfg\SOFTWARE_touch.LOG2" -Force
Get-ChildItem "g:\piano-win\cur_cfg\*_touch*" -Force | ForEach-Object { attrib -R -H -S $_.FullName }

reg load HKLM\PIANO_SYS "g:\piano-win\cur_cfg\SYSTEM_touch"
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouch" /v Type /t REG_DWORD /d 1 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouch" /v Start /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouch" /v ErrorControl /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouch" /v ImagePath /t REG_EXPAND_SZ /d "\SystemRoot\System32\drivers\PianoTouch.sys" /f

reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouchSvc" /v Type /t REG_DWORD /d 16 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouchSvc" /v Start /t REG_DWORD /d 2 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouchSvc" /v ErrorControl /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouchSvc" /v ObjectName /t REG_SZ /d "LocalSystem" /f
reg add "HKLM\PIANO_SYS\ControlSet001\Services\PianoTouchSvc" /v ImagePath /t REG_EXPAND_SZ /d "C:\Windows\System32\PianoTouchSvc.exe" /f
reg unload HKLM\PIANO_SYS

reg load HKLM\PIANO_SW "g:\piano-win\cur_cfg\SOFTWARE_touch"
reg delete "HKLM\PIANO_SW\Microsoft\Windows\CurrentVersion\Run" /v PianoTouchAgent /f 2>$null
reg unload HKLM\PIANO_SW

Write-Host "REGISTERED_PIANO_TOUCH_SVC_OK" -ForegroundColor Green
