param([Parameter(Mandatory)][string]$Gallery)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
# Initialize UIA before registering the native Win32 combo box and trackbar proxies.
$null=[System.Windows.Automation.AutomationElement]::RootElement
Add-Type -AssemblyName UIAutomationClientsideProviders
[System.Windows.Automation.ClientSettings]::RegisterClientSideProviders(
    [UIAutomationClientsideProviders.UIAutomationClientSideProviders]::ClientSideProviderDescriptionTable)
$api = [System.Windows.Automation.AutomationElement]
$tree = [System.Windows.Automation.TreeScope]::Descendants
function Find-Control($name, $type) {
    $condition = [System.Windows.Automation.PropertyCondition]::new($api::NameProperty,$name)
    $match = $root.FindAll($tree,$condition) | Where-Object { $_.Current.ControlType.ProgrammaticName -eq "ControlType.$type" } | Select-Object -First 1
    if (!$match) { throw "Missing $type '$name'" }
    return $match
}
$app = Start-Process -FilePath $Gallery -PassThru
try {
    for($i=0;$i -lt 80;$i++){
        Start-Sleep -Milliseconds 100
        $app.Refresh()
        if($app.HasExited){throw "Gallery exited early"}
        if($app.MainWindowHandle -ne [IntPtr]::Zero){break}
    }
    $root=$api::FromHandle($app.MainWindowHandle)
    if(!$root){throw 'Gallery did not open'}
    [void](Find-Control 'GDI Controls logo' Image)
    [void](Find-Control 'GDI Controls' Text)
    [void](Find-Control 'WIN32   /   C++17' Text)
    [void](Find-Control 'Build form' Group)
    [void](Find-Control 'Reset' Hyperlink)
    [void](Find-Control 'change accent' Hyperlink)
    [void](Find-Control 'Controls' List)
    $edit=Find-Control 'Project name' Edit
    $value=$edit.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    if($value.Current.Value -ne 'Northwind'){throw 'Unexpected initial value'}
    $filter=(Find-Control 'Filter controls' Edit).GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $filter.SetValue('completion')
    function Open-Demo($name) {
        $row=Find-Control $name ListItem
        $row.SetFocus()
        $toggle=$row.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        $toggle.Toggle()
        if($toggle.Current.ToggleState -ne 'On'){throw "List toggle failed for '$name'"}
    }
    Open-Demo 'Progress, Track completion'
    [void](Find-Control 'Unknown length' ProgressBar)
    $filter.SetValue('')
    Open-Demo 'Build form, Combine several controls'
    $button=Find-Control 'Run build' Button
    $invoke=$button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
    $progress=(Find-Control 'Build progress' ProgressBar).GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern)
    if(!$progress.Current.IsReadOnly -or $progress.Current.Value -ne 65){throw 'Incorrect initial range'}
    $invoke.Invoke()
    for($i=0;$i -lt 20 -and $progress.Current.Value -ne 80;$i++){Start-Sleep -Milliseconds 50}
    if($progress.Current.Value -ne 80){throw 'Button invocation failed'}
    $check=(Find-Control 'Enable build action' CheckBox).GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    $check.Toggle()
    for($i=0;$i -lt 20 -and $button.Current.IsEnabled;$i++){Start-Sleep -Milliseconds 50}
    if($button.Current.IsEnabled -or $check.Current.ToggleState -ne 'Off'){throw 'Disabled state failed'}
    function Invoke-Link($name) {
        $link = Find-Control $name Hyperlink
        $link.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 150
    }
    Open-Demo 'Style lab, Adjust a style live'
    [void](Find-Control 'Font weight' ComboBox)
    $sliders = $root.FindAll($tree, [System.Windows.Automation.PropertyCondition]::new(
        $api::ControlTypeProperty, [System.Windows.Automation.ControlType]::Slider))
    if ($sliders.Count -ne 2) { throw 'Missing Style lab sliders' }
    $size = $sliders[0].GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern)
    $size.SetValue(13)
    [void](Find-Control 'Font size    13 pt' Text)
    Invoke-Link 'Restore defaults'
    if ($size.Current.Value -ne 10) { throw 'Font size was not restored' }
    Open-Demo 'Rich link, Embed actions in a sentence'
    Invoke-Link 'samples'
    [void](Find-Control 'Last event: ItemEvent::Activated, piece 3, action 11' Text)
    Open-Demo 'Tree, Explore project folders'
    [void](Find-Control 'Project files' Tree)
    $assets = Find-Control 'Assets, Images and branding' TreeItem
    $expand = $assets.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern)
    if ($expand.Current.ExpandCollapseState -ne 'Collapsed') { throw 'Assets should start collapsed' }
    $expand.Expand()
    [void](Find-Control 'logo.png, Transparent image, 512 × 512' TreeItem)
    $assets = Find-Control 'Assets, Images and branding' TreeItem
    $assets.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Collapse()
    Open-Demo 'List, Filter and select items'
    [void](Find-Control 'Builds' List)
    [void](Find-Control 'Build 5000, main branch, Queued' ListItem)
    Write-Output 'All gallery roles, values, actions and disabled state passed'
} finally {
    if(!$app.HasExited){
        [void]$app.CloseMainWindow()
        if(!$app.WaitForExit(5000)){ $app.Kill(); throw 'Gallery did not close' }
    }
}
