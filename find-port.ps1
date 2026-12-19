$usbSerialPorts = @(
    Get-PnpDevice -PresentOnly -Class Ports -ErrorAction SilentlyContinue |
        Where-Object { $_.FriendlyName -match 'CH340|CH910|CP210|USB.?Serial|USB.?UART|FTDI' }
)

if ($usbSerialPorts.Count -eq 1 -and $usbSerialPorts[0].FriendlyName -match '\((COM\d+)\)') {
    Write-Output $Matches[1]
}
