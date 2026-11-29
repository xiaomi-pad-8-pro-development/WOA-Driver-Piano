$ErrorActionPreference = "Stop"
cmd /c 'reg unload HKLM\PIANO_SW >nul 2>&1'
attrib -R -H -S "g:\piano-win\cur_cfg\SOFTWARE_touch*" 2>$null
reg load HKLM\PIANO_SW "g:\piano-win\cur_cfg\SOFTWARE_touch"
reg add "HKLM\PIANO_SW\Microsoft\Windows\CurrentVersion\Policies\System" /v PromptOnSecureDesktop /t REG_DWORD /d 0 /f
reg add "HKLM\PIANO_SW\Microsoft\Windows\CurrentVersion\Policies\System" /v ConsentPromptBehaviorAdmin /t REG_DWORD /d 0 /f
reg unload HKLM\PIANO_SW
Write-Host "UAC_DISABLED_OK" -ForegroundColor Green
