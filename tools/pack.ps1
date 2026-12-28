param([string]$Source, [string]$Target)

$ErrorActionPreference = "Stop"
$raw = [IO.File]::ReadAllBytes($Source)
$packed = New-Object IO.MemoryStream
$packed.Write([Text.Encoding]::ASCII.GetBytes("CMD1"), 0, 4)
$packed.Write([BitConverter]::GetBytes([uint32]$raw.Length), 0, 4)
$deflate = New-Object IO.Compression.DeflateStream($packed, [IO.Compression.CompressionLevel]::Optimal, $true)
$deflate.Write($raw, 0, $raw.Length)
$deflate.Dispose()
[IO.File]::WriteAllBytes($Target, $packed.ToArray())