$d = Join-Path $PSScriptRoot "downloads"
$log = Join-Path $d '_download.log'
$py  = 'python'
function Test-Zip($p) {
    & $py -I -c "import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); sys.exit(1 if z.testzip() else 0)" $p 2>$null
    return ($LASTEXITCODE -eq 0)
}
function Get-One($name, $url, $expected) {
    $path = Join-Path $d $name
    for ($i = 1; $i -le 60; $i++) {
        $have = 0; if (Test-Path $path) { $have = (Get-Item $path).Length }
        if ($expected -gt 0 -and $have -eq $expected) { "$name OK por tamano ($have)" | Add-Content $log; return $true }
        & curl.exe -sSL --connect-timeout 20 --max-time 600 -C - -o $path $url
        $code = $LASTEXITCODE
        $have = 0; if (Test-Path $path) { $have = (Get-Item $path).Length }
        "$name intento $i curl=$code tamano=$have" | Add-Content $log
        if ($code -eq 33 -or $code -eq 22) { Remove-Item $path -Force -ErrorAction SilentlyContinue }
        if ($expected -gt 0) { if ($have -eq $expected) { return $true } }
        elseif ($code -eq 0 -and (Test-Zip $path)) { "$name zip valido ($have)" | Add-Content $log; return $true }
        Start-Sleep -Seconds 5
    }
    "$name FALLO tras 60 intentos" | Add-Content $log
    return $false
}
Remove-Item $log -ErrorAction SilentlyContinue
# los zips de GitHub truncados no se pueden reanudar: se descartan y se repiten desde cero
foreach ($n in 'cocos2d-x-4.0.zip', '3rdparty-metal-support-22.zip') { Remove-Item (Join-Path $d $n) -Force -ErrorAction SilentlyContinue }
$ok = @{}
$ok['cmdline']  = Get-One 'cmdline.zip' 'https://dl.google.com/android/repository/commandlinetools-win-16111833_latest.zip' 154957218
$ok['gradle']   = Get-One 'gradle-8.14.3-bin.zip' 'https://services.gradle.org/distributions/gradle-8.14.3-bin.zip' 137393837
$ok['cocos']    = Get-One 'cocos2d-x-4.0.zip' 'https://github.com/cocos2d/cocos2d-x/archive/refs/tags/cocos2d-x-4.0.zip' 0
$ok['3rdparty'] = Get-One '3rdparty-metal-support-22.zip' 'https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/metal-support-22.zip' 0
"RESULTADO: " + (($ok.GetEnumerator() | % { "$($_.Key)=$($_.Value)" }) -join ' ') | Add-Content $log
'DONE'
