# 任务六离线校时。只对用户选定的串口查询固件标识，收到 T06 时钟的回复后再发 SET。
param([string]$PortName = '')
$ErrorActionPreference = 'Stop'
function Set-WioClockFromComputer($Device) {
    # 读取板子上的时区设置，用电脑 UTC 时间换算，不要求 Windows 本身也处于东八区。
    $offset = $null
    for ($n = 0; $n -lt 3 -and $null -eq $offset; $n++) {
        $Device.WriteLine('TIME?')
        $timer = [Diagnostics.Stopwatch]::StartNew()
        while ($timer.ElapsedMilliseconds -lt 1800) {
            try { $line = $Device.ReadLine().Trim() } catch [TimeoutException] { continue }
            if ($line -match '^WIO_T06 UTC_MIN=(-?\d+)$') { $offset = [int]$Matches[1]; break }
        }
    }
    if ($null -eq $offset -or $offset -lt -720 -or $offset -gt 840) {
        throw '没有收到任务六时钟标识，请核对端口和固件。没有发送 SET。'
    }
    $culture = [Globalization.CultureInfo]::InvariantCulture
    $format = 'yyyy-MM-dd HH:mm:ss'
    $target = [DateTime]::UtcNow.AddMinutes($offset)
    if ($target.Year -lt 2000 -or $target.Year -gt 2063) { throw '电脑日期超出 RTC 支持范围。' }
    $Device.WriteLine('SET ' + $target.ToString($format,$culture))
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $ack = $false
    while ($timer.ElapsedMilliseconds -lt 4000) {
        try { $line = $Device.ReadLine().Trim() } catch [TimeoutException] { continue }
        if ($line.StartsWith('SET accepted')) { $ack = $true; continue }
        if ($ack -and $line -match '^RTC=(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})') {
            $stamp = $Matches[1]
            $actual = [DateTime]::ParseExact($stamp,$format,$culture)
            if ([Math]::Abs(($actual - [DateTime]::UtcNow.AddMinutes($offset)).TotalSeconds) -gt 3) {
                throw 'RTC 读回值和电脑时间偏差超过 3 秒，请重新校时。'
            }
            Write-Output "校时成功，开发板读回 $stamp"
            return
        }
    }
    throw '已发送 SET，但没有收到完整读回。请检查开发板屏幕。'
}
if ($MyInvocation.InvocationName -eq '.') { return }
$names = [IO.Ports.SerialPort]::GetPortNames()
if (!$names) { throw '没有找到串口。请用 USB 数据线连接开发板。' }
Write-Output ('可用串口 ' + ($names -join ' / '))
if (!$PortName) { $PortName = Read-Host '请关闭 Arduino 串口监视器，输入开发板端口，例如 COM7' }
$PortName = $PortName.Trim().ToUpperInvariant()
if ($PortName -notmatch '^COM[0-9]+$' -or $names -notcontains $PortName) { throw '端口无效，已退出。' }
$serial = [IO.Ports.SerialPort]::new($PortName,115200)
try {
    $serial.ReadTimeout=350
    $serial.WriteTimeout=1000
    $serial.DtrEnable=$true
    $serial.Open()
    Start-Sleep -Milliseconds 500
    Set-WioClockFromComputer $serial
} finally {
    $serial.Dispose()
}
