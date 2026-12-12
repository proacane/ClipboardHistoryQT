param([Parameter(Mandatory)][string]$Path)
$ErrorActionPreference = 'Stop'
$r = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
if ($r.status -ne 'ok' -or $r.build_type -ne 'Release') { throw '基准未成功完成或不是 Release' }
if ($r.mode -notin @('full','smoke')) { throw '未知基准模式' }
if ($r.mode -eq 'full' -and ($r.image_width -ne 3840 -or $r.image_height -ne 2160 -or $r.window_checkpoints.Count -ne 10)) { throw '完整负载缺少 4K 图片或窗口周期采样' }
$expected = if ($r.mode -eq 'full') { @(10000,100000,500000,1000000) } else { @(1000) }
if ($r.measurements.Count -ne ($expected.Count * 6 + 4)) { throw '测量项数量错误' }
foreach ($n in $expected) {
  foreach ($case in @('recent','common','sparse','missing','deep','count')) {
    $m = @($r.measurements | Where-Object { $_.name -eq "search/$case/$n" })
    if ($m.Count -ne 1 -or $m[0].samples_ms.Count -lt 3) { throw "缺少搜索样本 $case/$n" }
  }
}
foreach ($name in @('image/cycle','image/duplicate','text/roundtrip','window/cycle')) {
  if (@($r.measurements | Where-Object name -eq $name).Count -ne 1) { throw "缺少 $name" }
}
foreach ($m in $r.measurements) {
  if ($m.p95_ms -lt $m.median_ms -or $m.after.rss_bytes -le 0 -or $m.after.handles -le 0 -or $m.after.threads -le 0 -or $m.cpu_ms -lt 0) { throw "指标非法 $($m.name)" }
}
Write-Output "基准 JSON 验证通过：$($r.measurements.Count) 项"
