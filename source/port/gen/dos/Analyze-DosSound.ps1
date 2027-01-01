[CmdletBinding()]
param()
# Static Ghidra analysis of the five DOS sound drivers (*SOUND.CVL of build/dosdata), each as a 16-bit real-mode
# load module at 0000:0000. Output: build/dos-sound-analysis/<driver>/listing.txt, functions.tsv, decompiled/.
# Unreviewed navigation for docs/dos-audio-ibm-record.md; it never touches CIVWIN or the Windows project.
$ErrorActionPreference = 'Stop'
$dsRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$dsData = Join-Path $dsRoot 'claude\port\build\dosdata'
$dsOutput = Join-Path $dsRoot 'claude\port\build\dos-sound-analysis'
$dsProjects = Join-Path $dsOutput 'ghidra'
$dsInput = Join-Path $dsOutput 'input'
$dsName = 'DosSound-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
New-Item -ItemType Directory -Force -Path $dsProjects, $dsInput | Out-Null
foreach ($n in 'NSOUND', 'ISOUND', 'TSOUND', 'ASOUND', 'RSOUND') {
    Copy-Item -LiteralPath (Join-Path $dsData "$n.CVL") -Destination (Join-Path $dsInput "$n.CVL") -Force
    Set-ItemProperty -LiteralPath (Join-Path $dsInput "$n.CVL") -Name IsReadOnly -Value $false
}
# The same exclusive operation lock as Civ-Ghidra.Common.ps1 (one Ghidra project operation at a time).
$dsLockPath = Join-Path $dsRoot 'analysis\ghidra\.automation.lock'
$dsLock = [IO.File]::Open($dsLockPath, 'OpenOrCreate', 'ReadWrite', 'None')
$dsPreviousJava = $env:JAVA_HOME
try {
    $env:JAVA_HOME = Join-Path $dsRoot 'tools\jdk-21.0.12.1+1'
    $dsAnalyzer = Join-Path $dsRoot 'tools\ghidra_12.1.3_PUBLIC\support\analyzeHeadless.bat'
    & $dsAnalyzer $dsProjects $dsName -import $dsInput `
        -loader BinaryLoader -processor 'x86:LE:16:Real Mode' -noanalysis `
        -scriptPath $PSScriptRoot -postScript DosSoundAnalysis.java $dsOutput `
        -log (Join-Path $dsOutput 'ghidra.log') `
        -scriptlog (Join-Path $dsOutput 'script.log')
    if ($LASTEXITCODE -ne 0) { throw "DOS sound static analysis failed: $LASTEXITCODE" }
}
finally {
    $env:JAVA_HOME = $dsPreviousJava
    $dsLock.Dispose()
}
