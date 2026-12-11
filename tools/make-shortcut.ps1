# Erstellt assets\icon.ico (PNG-basiert) und eine Desktop-Verknüpfung "Challengewerk" auf build\Challengewerk.exe.
$root = Split-Path -Parent $PSScriptRoot
$png = [IO.File]::ReadAllBytes("$root\assets\icon.png")
$ms = New-Object IO.MemoryStream
$bw = New-Object IO.BinaryWriter($ms)
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]1)       # Header: 1 Bild
$bw.Write([Byte]0); $bw.Write([Byte]0); $bw.Write([Byte]0); $bw.Write([Byte]0) # 256x256
$bw.Write([UInt16]1); $bw.Write([UInt16]32); $bw.Write([UInt32]$png.Length); $bw.Write([UInt32]22)
$bw.Write($png); $bw.Flush()
[IO.File]::WriteAllBytes("$root\assets\icon.ico", $ms.ToArray())

# Desktop-Verknüpfung auf die native App (vorher .\build.ps1 ausführen).
$exe = "$root\build\Challengewerk.exe"
if (-not (Test-Path $exe)) { throw "Nicht gefunden: $exe (zuerst .\build.ps1 ausführen)" }
$desktop = [Environment]::GetFolderPath('Desktop')
$ws = New-Object -ComObject WScript.Shell
$lnk = $ws.CreateShortcut("$desktop\Challengewerk.lnk")
$lnk.TargetPath = $exe
$lnk.Arguments = ''
$lnk.WorkingDirectory = "$root\build"
$lnk.IconLocation = "$exe,0"
$lnk.Description = 'Challengewerk – LoL-Challenge-Tracker'
$lnk.Save()
Write-Output "Verknüpfung erstellt: $desktop\Challengewerk.lnk"
