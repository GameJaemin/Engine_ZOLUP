param([string]$Kind, [string]$Initial)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Add-Type -AssemblyName System.Windows.Forms
if ($Kind -eq 'folder') {
    $dialog = New-Object Windows.Forms.FolderBrowserDialog
    $dialog.Description = 'Choose the parent folder for the ZOLUP export'
    $dialog.SelectedPath = $Initial
} else {
    $dialog = if ($Kind -eq 'save') { New-Object Windows.Forms.SaveFileDialog } else { New-Object Windows.Forms.OpenFileDialog }
    if (Test-Path -LiteralPath $Initial -PathType Container) { $dialog.InitialDirectory = $Initial }
    switch ($Kind) {
        'save' { $dialog.Filter = 'BabyDoll project (*.babydoll.json)|*.babydoll.json'; $dialog.FileName = 'Gallery.babydoll.json'; $dialog.DefaultExt = 'babydoll.json' }
        'project' { $dialog.Filter = 'BabyDoll project (*.babydoll.json)|*.babydoll.json' }
        'model' { $dialog.Filter = 'glTF model (*.gltf)|*.gltf' }
        'sound' { $dialog.Filter = 'WAV file (*.wav)|*.wav' }
    }
}
try {
    if ($dialog.ShowDialog() -eq 'OK') {
        if ($Kind -eq 'folder') { [Console]::WriteLine($dialog.SelectedPath) } else { [Console]::WriteLine($dialog.FileName) }
    }
} finally { $dialog.Dispose() }
