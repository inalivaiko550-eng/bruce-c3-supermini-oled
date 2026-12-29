param(
    [string[]]$Pages = @(
        'D:\bruce_c3\case\Bruce_C3_case_sheet1.png',
        'D:\bruce_c3\case\Bruce_C3_case_sheet2.png'
    ),
    [string]$Printer = 'ECOSYS M6630cidn'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$script:pageList = @()
foreach ($p in $Pages) { $script:pageList += (Resolve-Path -LiteralPath $p).Path }
$script:pageIndex = 0
$script:printLog = New-Object System.Collections.Generic.List[string]

$doc = New-Object System.Drawing.Printing.PrintDocument
$doc.PrinterSettings.PrinterName = $Printer
if (-not $doc.PrinterSettings.IsValid) { throw "Printer not valid: $Printer" }
$ps = $doc.PrinterSettings
$ps.DefaultPageSettings.PaperSize = @($ps.PaperSizes | Where-Object { $_.PaperName -eq 'A4' })[0]
$ps.DefaultPageSettings.Landscape = $false
$ps.DefaultPageSettings.Color = $true
$ps.DefaultPageSettings.Margins = New-Object System.Drawing.Printing.Margins(0, 0, 0, 0)
$doc.OriginAtMargins = $false
$doc.DocumentName = 'Bruce C3 case templates 1:1'
$doc.PrintController = New-Object System.Drawing.Printing.StandardPrintController

$doc.add_PrintPage({
    param($sender, $e)
    $path = $script:pageList[$script:pageIndex]
    $img = [System.Drawing.Image]::FromFile($path)
    $e.Graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $e.Graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $e.Graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $e.Graphics.DrawImage($img, $e.PageBounds)
    $script:printLog.Add(("page {0}: {1} ({2}x{3} px) -> PageBounds={4} dpi={5}" -f `
        ($script:pageIndex + 1), (Split-Path $path -Leaf), $img.Width, $img.Height, $e.PageBounds, $e.Graphics.DpiX))
    $img.Dispose()
    $script:pageIndex++
    $e.HasMorePages = ($script:pageIndex -lt $script:pageList.Count)
})

$doc.Print()
$doc.Dispose()
"Print job submitted. Pages rendered: $($script:pageIndex)"
$script:printLog
Start-Sleep -Seconds 2
Get-PrintJob -PrinterName $Printer -ErrorAction SilentlyContinue |
    Select-Object ID, DocumentName, JobStatus, TotalPages, PagesPrinted, SubmittedTime |
    Format-Table -AutoSize
Get-Printer -Name $Printer | Select-Object Name, PrinterStatus, JobCount | Format-List
