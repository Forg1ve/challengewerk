# Erstellt assets\icon.ico (PNG-basiert) und eine Desktop-Verknüpfung "Challengewerk".
$root = Split-Path -Parent $PSScriptRoot
$png = [IO.File]::ReadAllBytes("$root\assets\icon.png")
$ms = New-Object IO.MemoryStream
$bw = New-Object IO.BinaryWriter($ms)
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]1)       # Header: 1 Bild
$bw.Write([Byte]0); $bw.Write([Byte]0); $bw.Write([Byte]0); $bw.Write([Byte]0) # 256x256
$bw.Write([UInt16]1); $bw.Write([UInt16]32); $bw.Write([UInt32]$png.Length); $bw.Write([UInt32]22)
$bw.Write($png); $bw.Flush()
[IO.File]::WriteAllBytes("$root\assets\icon.ico", $ms.ToArray())

$desktop = [Environment]::GetFolderPath('Desktop')
$ws = New-Object -ComObject WScript.Shell
$lnk = $ws.CreateShortcut("$desktop\Challengewerk.lnk")
$lnk.TargetPath = "$root\node_modules\electron\dist\electron.exe"
$lnk.Arguments = "`"$root`""
$lnk.WorkingDirectory = $root
$lnk.IconLocation = "$root\assets\icon.ico"
$lnk.Description = 'Challengewerk – LoL-Challenge-Tracker'
$lnk.Save()
Write-Output "Verknüpfung erstellt: $desktop\Challengewerk.lnk"
