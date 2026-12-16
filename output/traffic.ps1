$ErrorActionPreference = 'SilentlyContinue'
$ProgressPreference    = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Https = {
    param($Count, $Gap)
    $sites = 'https://example.com', 'https://www.cloudflare.com', 'https://www.google.com', 'https://www.wikipedia.org', 'https://github.com'
    $web = New-Object Net.WebClient
    for ($i = 0; $i -lt $Count; $i++) { try { $null = $web.DownloadData(($sites | Get-Random)) } catch {}; Start-Sleep -Milliseconds $Gap }
}
$Http = {
    param($Count, $Gap)
    $web = New-Object Net.WebClient
    for ($i = 0; $i -lt $Count; $i++) { try { $null = $web.DownloadString('http://example.com') } catch {}; Start-Sleep -Milliseconds $Gap }
}
$Dns = {
    param($Count, $Gap)
    $names = 'example.com', 'cloudflare.com', 'google.com', 'wikipedia.org', 'github.com', 'naver.com', 'microsoft.com', 'apple.com'
    for ($i = 0; $i -lt $Count; $i++) { try { $null = [Net.Dns]::GetHostAddresses(('{0}.{1}' -f (Get-Random -Maximum 99999), ($names | Get-Random))) } catch {}; Start-Sleep -Milliseconds $Gap }
}
$Ntp = {
    param($Count, $Gap)
    for ($i = 0; $i -lt $Count; $i++) {
        try {
            $udp = New-Object Net.Sockets.UdpClient
            $udp.Client.ReceiveTimeout = 2000
            $packet = New-Object byte[] 48
            $packet[0] = 0x1B
            $null = $udp.Send($packet, 48, 'time.windows.com', 123)
            $remote = New-Object Net.IPEndPoint([Net.IPAddress]::Any, 0)
            $null = $udp.Receive([ref]$remote)
            $udp.Close()
        } catch {}
        Start-Sleep -Milliseconds $Gap
    }
}
$Udp = {
    param($Count, $Gap)
    $udp     = New-Object Net.Sockets.UdpClient
    $payload = New-Object byte[] 512
    for ($i = 0; $i -lt $Count; $i++) { try { $null = $udp.Send($payload, $payload.Length, ('192.0.2.{0}' -f (Get-Random -Minimum 1 -Maximum 250)), (Get-Random -Minimum 40000 -Maximum 40100)) } catch {}; Start-Sleep -Milliseconds $Gap }
    $udp.Close()
}
$Ping = {
    param($Count)
    $null = ping -n $Count 8.8.8.8
}
$Big = {
    param($Bytes)
    try { $null = (New-Object Net.WebClient).DownloadData("https://speed.cloudflare.com/__down?bytes=$Bytes") } catch {}
}

function Invoke-Phase($Name, $Seconds, $Jobs) {
    Write-Host ('{0}  {1}' -f (Get-Date -Format 'HH:mm:ss'), $Name)
    $running = foreach ($job in $Jobs) { Start-Job -ScriptBlock $job[0] -ArgumentList $job[1] }
    Start-Sleep -Seconds $Seconds
    $running | Stop-Job -PassThru | Remove-Job -Force
}

Write-Host 'netorch traffic demo (about 100 seconds). Press Ctrl+C to stop.'
Write-Host 'UDP test packets go to 192.0.2.0/24 (TEST-NET, reserved, never routed).'
Invoke-Phase '1/6 quiet - intro'                         12 @()
Invoke-Phase '2/6 HTTPS rising - melody'                 14 @(, @($Https, @(20, 600)))
Invoke-Phase '3/6 HTTPS + HTTP + UDP + DNS - piano, bass' 16 @(@($Https, @(32, 300)), @($Http, @(30, 400)), @($Udp, @(400, 40)), @($Dns, @(60, 200)))
Invoke-Phase '4/6 DNS + ping + NTP - rhythm'             16 @(@($Dns, @(90, 130)), @($Ping, @(16)), @($Ntp, @(14, 1000)), @($Https, @(10, 1300)))
Invoke-Phase '5/6 everything + big download - tutti'     20 @(@($Big, @(60000000)), @($Https, @(45, 200)), @($Http, @(30, 300)), @($Udp, @(600, 30)), @($Dns, @(90, 130)), @($Ping, @(18)), @($Ntp, @(10, 1300)))
Invoke-Phase '6/6 fading out'                            14 @(, @($Https, @(5, 2500)))
Write-Host ('{0}  done' -f (Get-Date -Format 'HH:mm:ss'))
