# Run against a genuine synthetic benchmark result, then verify corrupt results are rejected.
param([Parameter(Mandatory)][string]$ResultsPath)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$checker = Join-Path $repo 'tools/check_benchmark.ps1'
& $checker -Path $ResultsPath
$original = Get-Content -LiteralPath $ResultsPath -Raw
$scratch = Join-Path $repo ('build/test-scratch/benchmark-contract-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
$corruptPath = Join-Path $scratch 'corrupt.json'
function Assert-Rejected($Data, [string]$Case) {
    $Data | ConvertTo-Json -Depth 30 | Set-Content -LiteralPath $corruptPath -Encoding utf8
    $rejected = $false
    try { & $checker -Path $corruptPath } catch { $rejected = $true }
    if (!$rejected) { throw "校验器错误接受：$Case" }
    Write-Output "已拒绝：$Case"
}
try {
    $data = $original | ConvertFrom-Json; $data.status = 'failed'; Assert-Rejected $data '失败状态'
    $data = $original | ConvertFrom-Json; $data.measurements = @($data.measurements | Select-Object -Skip 1); Assert-Rejected $data '缺失搜索项'
    $data = $original | ConvertFrom-Json; $data.measurements[0].samples_ms = @(); Assert-Rejected $data '缺失样本'
    $data = $original | ConvertFrom-Json; $data.measurements[0].after.handles = 0; Assert-Rejected $data '非法句柄数'
    $data = $original | ConvertFrom-Json; $data.measurements[0].cpu_ms = -1; Assert-Rejected $data '负 CPU 时间'
    $data = $original | ConvertFrom-Json; $data.measurements += $data.measurements[0]; Assert-Rejected $data '重复搜索项'
    $data = $original | ConvertFrom-Json; $data.mode = 'unknown'; Assert-Rejected $data '未知模式'
    Write-Output '输出契约测试通过：有效结果与七项损坏结果'
} finally {
    # Only remove this invocation's known file and empty directory.
    if (Test-Path -LiteralPath $corruptPath) { Remove-Item -LiteralPath $corruptPath }
    Remove-Item -LiteralPath $scratch
}
