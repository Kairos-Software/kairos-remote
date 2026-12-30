# Compila y firma los dos APK de Android (entrada 040), con el SDK de D:\Android\Sdk:
#   KairosRemote-android.apk          la app (sin accesibilidad: Play Protect no la bloquea)
#   KairosRemote-control-android.apk  el complemento con el servicio de accesibilidad (app_movil\control)
# Los dos se firman con la MISMA clave de produccion: el complemento solo acepta ordenes de una app
# firmada igual (permiso de firma). La clave se crea la primera vez en
#   %LOCALAPPDATA%\KairosRemote\firma\kairos-android.p12
# con una contrasena aleatoria guardada cifrada con DPAPI (solo este usuario de Windows la lee).
# RESPALDAR esa carpeta y la contrasena (app_movil\mostrar-clave-firma.ps1): sin ellas no se pueden
# publicar actualizaciones que se instalen encima de las versiones ya instaladas.
$ErrorActionPreference='Stop'
$env:JAVA_HOME=(Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*')[0].FullName
$env:Path="$env:JAVA_HOME\bin;$env:Path"
$k="$env:LOCALAPPDATA\KairosRemote\herramientas\k26\kotlinc"
$b='D:\Android\Sdk\build-tools\36.0.0'
$a='D:\Android\Sdk\platforms\android-36\android.jar'
$out=New-Item -Force -Type Directory "$env:LOCALAPPDATA\KairosRemote\panel\paquetes"
$firma="$env:LOCALAPPDATA\KairosRemote\firma"
$key="$firma\kairos-android.p12"
$claveDpapi="$firma\clave.dpapi"
function Assert-Step {if($LASTEXITCODE){throw "Error $LASTEXITCODE"}}
Add-Type -AssemblyName System.Security

# ---- Clave de firma de produccion ----------------------------------------------------------------
if(!(Test-Path $key)){
 New-Item -Force -Type Directory $firma | Out-Null
 $azar=New-Object byte[] 24
 [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($azar)
 $pw=[Convert]::ToBase64String($azar).Replace('+','A').Replace('/','B').TrimEnd('=')
 $env:KR_FIRMA=$pw
 keytool -genkeypair -storetype PKCS12 -keystore $key -storepass:env KR_FIRMA -keypass:env KR_FIRMA -alias kairos -keyalg RSA -keysize 3072 -validity 10000 -dname 'CN=Grupo Kairos, O=Grupo Kairos, C=AR'
 Assert-Step
 $cifrada=[Security.Cryptography.ProtectedData]::Protect([Text.Encoding]::UTF8.GetBytes($pw),$null,'CurrentUser')
 [IO.File]::WriteAllBytes($claveDpapi,$cifrada)
 Write-Host "Se creo la clave de firma de produccion en $firma. RESPALDALA junto con su contrasena." -ForegroundColor Yellow
}
$env:KR_FIRMA=[Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($claveDpapi),$null,'CurrentUser'))

function Build-Apk([string]$nombre,[string]$manifiesto,[string[]]$fuentes,[string]$recursos){
 $work=New-Item -Type Directory "$env:TEMP\kr-$([guid]::NewGuid())"
 Push-Location $work
 try {
  New-Item -Type Directory res/drawable | Out-Null
  if($recursos -and (Test-Path $recursos)){ Copy-Item -Recurse "$recursos/*" res/ }
  Copy-Item "$PSScriptRoot/../diseno_kairos_remote/marca/Logo.png" res/drawable/logo.png
  Copy-Item "$PSScriptRoot/../diseno_kairos_remote/marca/Icono.png" res/drawable/icon.png
  & "$b/aapt2.exe" compile --dir res -o res.zip
  Assert-Step
  & "$b/aapt2.exe" link -I $a --manifest $manifiesto --java . -o base.apk res.zip
  Assert-Step
  javac --release 8 -d classes (Get-ChildItem -Recurse -Filter R.java).FullName
  Assert-Step
  java -cp "$k/lib/*" org.jetbrains.kotlin.cli.jvm.K2JVMCompiler -no-stdlib -no-reflect $fuentes -classpath "$k/lib/kotlin-stdlib.jar;$a;classes" -d code.jar
  Assert-Step
  jar uf code.jar -C classes .
  Assert-Step
  & "$b/d8.bat" --min-api 24 --lib $a code.jar "$k/lib/kotlin-stdlib.jar"
  Assert-Step
  jar uf base.apk classes.dex
  Assert-Step
  & "$b/zipalign.exe" -f 4 base.apk aligned.apk
  Assert-Step
  $apk="$out/$nombre.apk"
  & "$b/apksigner.bat" sign --ks $key --ks-key-alias kairos --ks-pass env:KR_FIRMA --out $apk aligned.apk
  Assert-Step
  & "$b/apksigner.bat" verify --print-certs $apk
  Assert-Step
  (Get-FileHash $apk).Hash.ToLowerInvariant() | Set-Content "$out/$nombre.sha256" -Encoding ascii
  if($nombre -eq 'KairosRemote-android'){
   $xml=[xml](Get-Content -Raw -Encoding UTF8 -LiteralPath $manifiesto)
   $version=$xml.manifest.GetAttribute('versionName','http://schemas.android.com/apk/res/android')
   if($version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$'){throw 'versionName invalida'}
   $version | Set-Content "$out/$nombre.version" -Encoding ascii
  }
  $apk
 } finally {Pop-Location; Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue}
}

try {
 Build-Apk 'KairosRemote-android' "$PSScriptRoot/AndroidManifest.xml" (Get-ChildItem "$PSScriptRoot/*.kt").FullName ''
 # El complemento comparte con la app la traduccion de acciones (Gestos.kt usa Protocolo.kt).
 $control=@((Get-ChildItem "$PSScriptRoot/control/*.kt").FullName) + "$PSScriptRoot/Gestos.kt" + "$PSScriptRoot/Protocolo.kt"
 Build-Apk 'KairosRemote-control-android' "$PSScriptRoot/control/AndroidManifest.xml" $control "$PSScriptRoot/control/res"
} finally {Remove-Item Env:KR_FIRMA -ErrorAction SilentlyContinue}
