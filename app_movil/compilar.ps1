$ErrorActionPreference='Stop'
$env:JAVA_HOME=(Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*')[0].FullName
$env:Path="$env:JAVA_HOME\bin;$env:Path"
$k="$env:LOCALAPPDATA\KairosRemote\herramientas\k26\kotlinc"
$b='D:\Android\Sdk\build-tools\36.0.0'
$a='D:\Android\Sdk\platforms\android-36\android.jar'
$work=New-Item -Type Directory "$env:TEMP\kr-$([guid]::NewGuid())"
$out=New-Item -Force -Type Directory "$env:LOCALAPPDATA\KairosRemote\panel\paquetes"
$key="$env:LOCALAPPDATA\KairosRemote\android-test.jks"
function Assert-Step {if($LASTEXITCODE){throw "Error $LASTEXITCODE"}}
Push-Location $work
try {
 New-Item -Type Directory res/drawable | Out-Null
 Copy-Item -Recurse "$PSScriptRoot/res/*" res/   # xml/ y values/ (accesibilidad, entrada 038)
 Copy-Item "$PSScriptRoot/../diseno_kairos_remote/marca/Logo.png" res/drawable/logo.png
 Copy-Item "$PSScriptRoot/../diseno_kairos_remote/marca/Icono.png" res/drawable/icon.png
 & "$b/aapt2.exe" compile --dir res -o res.zip
 Assert-Step
 & "$b/aapt2.exe" link -I $a --manifest "$PSScriptRoot/AndroidManifest.xml" --java . -o base.apk res.zip
 Assert-Step
 javac --release 8 -d classes ar/com/grupokairos/remote/R.java
 Assert-Step
 java -cp "$k/lib/*" org.jetbrains.kotlin.cli.jvm.K2JVMCompiler -no-stdlib -no-reflect (Get-ChildItem "$PSScriptRoot/*.kt").FullName -classpath "$k/lib/kotlin-stdlib.jar;$a;classes" -d code.jar
 Assert-Step
 jar uf code.jar -C classes .
 Assert-Step
 & "$b/d8.bat" --min-api 24 --lib $a code.jar "$k/lib/kotlin-stdlib.jar"
 Assert-Step
 jar uf base.apk classes.dex
 Assert-Step
 & "$b/zipalign.exe" -f 4 base.apk aligned.apk
 Assert-Step
 if(!(Test-Path $key)){
  keytool -genkeypair -keystore $key -storepass android -keypass android -alias test -keyalg RSA -keysize 2048 -validity 3650 -dname 'CN=Kairos Test'
  Assert-Step
 }
 $apk="$out/KairosRemote-prueba-android.apk"
 & "$b/apksigner.bat" sign --ks $key --ks-pass pass:android --out $apk aligned.apk
 Assert-Step
 & "$b/apksigner.bat" verify --verbose $apk
 Assert-Step
 (Get-FileHash $apk).Hash.ToLowerInvariant() | Set-Content "$out/KairosRemote-prueba-android.sha256" -Encoding ascii
 $apk
} finally {Pop-Location}
