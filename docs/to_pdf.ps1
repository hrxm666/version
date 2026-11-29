$ErrorActionPreference = 'Stop'
$doc = 'D:\视觉作业\BackroomsProject\docs\项目说明.docx'
$pdf = 'D:\视觉作业\BackroomsProject\docs\项目说明.pdf'
$word = New-Object -ComObject Word.Application
$word.Visible = $false
$d = $word.Documents.Open($doc, $false, $true)
$d.SaveAs([ref]$pdf, [ref]17)
$pages = $d.ComputeStatistics(2)
Write-Output "pages=$pages"
$d.Close($false)
$word.Quit()
