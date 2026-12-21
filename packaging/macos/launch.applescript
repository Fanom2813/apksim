on run
  activate
  set apkFiles to choose file with prompt "Choose an Android APK to run in ApkSim" of type {"apk"} with multiple selections allowed
  my launchFiles(apkFiles)
end run
on open apkFiles
  my launchFiles(apkFiles)
end open
on launchFiles(apkFiles)
  repeat with f in apkFiles
    set p to POSIX path of f
    if p ends with ".apk" then
      do shell script "APKSIM_NOCACHE=1 APKSIM_STANDBY=0 /usr/local/bin/apksim --window front " & quoted form of p & " </dev/null >>\"$HOME/Library/Logs/ApkSim.log\" 2>&1 &"
    end if
  end repeat
end launchFiles
