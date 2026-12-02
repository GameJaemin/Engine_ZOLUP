param([switch]$SmokeTest)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$node = (Get-Command node.exe).Source
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$script:projectFile = $null
$script:data = $null
$script:exportFolder = $null
$script:root = $repo
$script:models = @{}
$script:cues = @{}
$script:characters = @{}
$script:settings = @{}

function Invoke-Adapter([hashtable]$Request) {
    $file = [IO.Path]::GetTempFileName()
    try {
        $Request.root = $script:root
        [IO.File]::WriteAllText($file, ($Request | ConvertTo-Json -Depth 16), [Text.UTF8Encoding]::new($false))
        $response = (& $node (Join-Path $PSScriptRoot 'cli.mjs') $file | Out-String) | ConvertFrom-Json
        if (-not $response.ok) { throw $response.error }
        return $response.result
    } finally {
        [IO.File]::Delete($file)
    }
}

function Choose-File($filter, $title, [switch]$Save, $initialDirectory, $name) {
    $dialog = if ($Save) { New-Object Windows.Forms.SaveFileDialog } else { New-Object Windows.Forms.OpenFileDialog }
    try {
        $dialog.Filter = $filter
        $dialog.Title = $title
        if ($initialDirectory -and (Test-Path -LiteralPath $initialDirectory)) { $dialog.InitialDirectory = $initialDirectory }
        if ($name) { $dialog.FileName = $name }
        if ($dialog.ShowDialog($form) -eq 'OK') { return $dialog.FileName }
    } finally { $dialog.Dispose() }
}

function Choose-Folder($title, $initialDirectory) {
    $dialog = New-Object Windows.Forms.FolderBrowserDialog
    try {
        $dialog.Description = $title
        $dialog.SelectedPath = $initialDirectory
        if ($dialog.ShowDialog($form) -eq 'OK') { return $dialog.SelectedPath }
    } finally { $dialog.Dispose() }
}

function Add-Button($parent, $label, [scriptblock]$action) {
    $button = New-Object Windows.Forms.Button
    $button.Text = $label
    $button.AutoSize = $true
    $button.Padding = [Windows.Forms.Padding]::new(6, 3, 6, 3)
    $parent.Controls.Add($button)
    $handler = {
        try { & $action } catch { [void][Windows.Forms.MessageBox]::Show($form, $_.Exception.Message, 'BabyDoll 콘텐츠 에디터', 'OK', 'Error') }
    }.GetNewClosure()
    $button.add_Click($handler)
    return $button
}

function Add-Row {
    $row = New-Object Windows.Forms.FlowLayoutPanel
    $row.AutoSize = $true
    $row.Width = 865
    $row.Margin = [Windows.Forms.Padding]::new(0, 0, 0, 8)
    $body.Controls.Add($row)
    return $row
}

function Add-Label($parent, $value, $width = 0) {
    $label = New-Object Windows.Forms.Label
    $label.Text = $value
    $label.Padding = [Windows.Forms.Padding]::new(0, 6, 0, 0)
    if ($width) { $label.Width = $width; $label.Height = 30 } else { $label.AutoSize = $true }
    $parent.Controls.Add($label)
    return $label
}

function Add-Heading($value) {
    $row = Add-Row
    $label = Add-Label $row $value
    $label.Font = [Drawing.Font]::new('Malgun Gothic', 12, [Drawing.FontStyle]::Bold)
}

function Add-Choice($row) {
    $field = New-Object Windows.Forms.ComboBox
    $field.DropDownStyle = 'DropDownList'
    $field.Width = 290
    $row.Controls.Add($field)
    return $field
}

function Get-Draft {
    $values = @{}
    foreach ($key in $script:settings.Keys) {
        $value = [double]$script:settings[$key].Value
        if ($value -ne [double]$script:data.values.$key) { $values[$key] = $value }
    }
    return @{ models = $script:models; cues = $script:cues; tuning = $values; characters = $script:characters }
}
function Has-Changes {
    if (-not $script:data) { return $false }
    $draft = Get-Draft
    return $draft.models.Count + $draft.cues.Count + $draft.tuning.Count + $draft.characters.Count -gt 0
}
function Confirm-Discard {
    return (-not (Has-Changes)) -or ([Windows.Forms.MessageBox]::Show($form, '저장하지 않은 변경을 버릴까요?', '프로젝트 변경', 'YesNo', 'Question') -eq 'Yes')
}
function Show-References {
    if (-not $script:data) { return }
    $door = if ($doorChoice.SelectedIndex -ge 0) { @($script:data.doors)[$doorChoice.SelectedIndex] }
    if ($door) {
        $modelStatus.Text = if ($script:models.ContainsKey($door.id)) {
            if ($script:models[$door.id]) { '저장 대기 · ' + $script:models[$door.id] } else { '저장 대기 · 씬 원본 복원' }
        } else { $door.model }
    }
    $cue = [string]$cueChoice.SelectedItem
    if ($cue) {
        $cueStatus.Text = if ($script:cues.ContainsKey($cue)) {
            if ($script:cues[$cue]) { '저장 대기 · ' + $script:cues[$cue] } else { '저장 대기 · 원래 소리 복원' }
        } else { @($script:data.cues.$cue) -join '  |  ' }
    }
    foreach ($actor in @('player', 'stitch')) {
        $entry = $script:characters[$actor]
        $text = if ($entry -and $entry.reset) { '저장 대기 · 기본 모델' }
            elseif ($entry) { '저장 대기 · ' + $entry.display }
            elseif ($script:data.characters.$actor.name) { $script:data.characters.$actor.name }
            else { '기본 모델' }
        $characterStatus[$actor].Text = $text
    }
}
function Show-Project($data) {
    $script:data = $data
    $script:models = @{}
    $script:cues = @{}
    $script:characters = @{}
    $doorChoice.Items.Clear()
    foreach ($door in @($data.doors)) { [void]$doorChoice.Items.Add($door.name + ' · ' + $door.id) }
    $doorChoice.SelectedIndex = 0
    foreach ($key in $script:settings.Keys) { $script:settings[$key].Value = [decimal]$data.values.$key }
    $editorPanel.Enabled = $true
    $projectStatus.Text = "$($data.name)  ·  배치 $($data.itemCount)개  ·  $script:projectFile"
    Show-References
}
function Show-CharacterEditor([string]$actor, [string]$testModel) {
    $base = $script:data.characters.$actor
    $pending = $script:characters[$actor]
    if ($pending -and $pending.reset) { $pending = $null }
    $values = if ($pending) { $pending } else { $base.bindings }
    $state = @{
        file = $(if ($pending) { $pending.file })
        display = $(if ($pending) { $pending.display } else { $base.name })
        info = $(if ($pending) { $pending.info } else { $base.info })
        bindings = @{}
    }
    foreach ($role in $base.roles) { $state.bindings[$role] = [string]$values.clips.$role }
    $dialog = New-Object Windows.Forms.Form
    $dialog.Text = if ($actor -eq 'player') { '플레이어 · 모델과 클립 연결' } else { '스티치 · 모델과 클립 연결' }
    $dialog.StartPosition = 'CenterParent'
    $dialog.Size = [Drawing.Size]::new(730, 690)
    $dialog.MinimumSize = [Drawing.Size]::new(620, 520)
    $dialog.Font = $form.Font
    $layout = New-Object Windows.Forms.TableLayoutPanel
    $layout.Dock = 'Fill'
    $layout.AutoScroll = $true
    $layout.Padding = [Windows.Forms.Padding]::new(16)
    $layout.ColumnCount = 2
    [void]$layout.ColumnStyles.Add([Windows.Forms.ColumnStyle]::new('Absolute', 220))
    [void]$layout.ColumnStyles.Add([Windows.Forms.ColumnStyle]::new('Percent', 100))
    $dialog.Controls.Add($layout)
    $pick = New-Object Windows.Forms.Button
    $pick.Text = '캐릭터 glTF 선택'
    $pick.AutoSize = $true
    $layout.Controls.Add($pick, 0, 0)
    $modelLabel = New-Object Windows.Forms.Label
    $modelLabel.AutoSize = $true
    $layout.Controls.Add($modelLabel, 1, 0)
    $roles = @{}
    $rowIndex = 1
    foreach ($role in $base.roles) {
        $label = New-Object Windows.Forms.Label
        $label.AutoSize = $true
        $label.Text = if ($role -in @('idle','walk','run')) { "$role (필수)" } else { $role }
        $layout.Controls.Add($label, 0, $rowIndex)
        $box = New-Object Windows.Forms.ComboBox
        $box.Dock = 'Top'
        $box.DropDownStyle = 'DropDownList'
        $layout.Controls.Add($box, 1, $rowIndex++)
        $roles[$role] = $box
    }
    $anchorLabel = New-Object Windows.Forms.Label
    $anchorLabel.AutoSize = $true
    $anchorLabel.Text = if ($actor -eq 'player') { '아이템 손 기준 노드' } else { '잡힘 카메라 기준 노드' }
    $layout.Controls.Add($anchorLabel, 0, $rowIndex)
    $anchor = New-Object Windows.Forms.ComboBox
    $anchor.Dock = 'Top'
    $anchor.DropDownStyle = 'DropDownList'
    $layout.Controls.Add($anchor, 1, $rowIndex++)
    $numbers = @{}
    foreach ($field in @(@('height','외형 높이 (cm)',10,2000), @('yaw','정면 보정 (°)',-360,360), @('groundOffset','접지 보정 (cm)',-500,500))) {
        $key, $label, $min, $max = $field
        $labelControl = New-Object Windows.Forms.Label
        $labelControl.Text = $label
        $labelControl.AutoSize = $true
        $layout.Controls.Add($labelControl, 0, $rowIndex)
        $control = New-Object Windows.Forms.NumericUpDown
        $control.DecimalPlaces = 2
        $control.Minimum = $min
        $control.Maximum = $max
        $control.Value = $values.$key
        $layout.Controls.Add($control, 1, $rowIndex++)
        $numbers[$key] = $control
    }
    $refresh = {
        $modelLabel.Text = if ($state.display) { $state.display } else { '모델을 선택하세요.' }
        foreach ($role in $roles.Keys) {
            $box = $roles[$role]
            $box.Items.Clear()
            [void]$box.Items.Add('')
            foreach ($clip in $state.info.clips) { [void]$box.Items.Add($clip) }
            $clip = $state.bindings[$role]
            if (-not $clip -or $box.Items.IndexOf($clip) -lt 0) {
                $clip = $state.info.clips | Where-Object { $_ -match "(^|[_ -])$role$" } | Select-Object -First 1
            }
            $index = if ($clip) { $box.Items.IndexOf($clip) } else { 0 }
            $box.SelectedIndex = [Math]::Max(0, $index)
        }
        $anchor.Items.Clear()
        [void]$anchor.Items.Add('')
        foreach ($nodeName in $state.info.nodes) { [void]$anchor.Items.Add($nodeName) }
        $anchor.SelectedIndex = [Math]::Max(0, $anchor.Items.IndexOf([string]$state.anchor))
    }.GetNewClosure()
    $state.anchor = $values.anchor
    if ($testModel) {
        $state.file = $testModel
        $state.info = Invoke-Adapter @{ action = 'inspect-character'; modelFile = $testModel }
        $state.display = [IO.Path]::GetFileName($testModel)
    }
    & $refresh
    $pick.add_Click({
        try {
            $file = Choose-File 'glTF (*.gltf)|*.gltf' '애니메이션이 포함된 캐릭터 모델 선택'
            if (-not $file) { return }
            $info = Invoke-Adapter @{ action = 'inspect-character'; modelFile = $file }
            foreach ($role in $roles.Keys) { $state.bindings[$role] = [string]$roles[$role].SelectedItem }
            $state.anchor = [string]$anchor.SelectedItem
            $state.file = $file
            $state.info = $info
            $state.display = [IO.Path]::GetFileName($file)
            & $refresh
        } catch { [void][Windows.Forms.MessageBox]::Show($dialog, $_.Exception.Message) }
    }.GetNewClosure())
    $apply = New-Object Windows.Forms.Button
    $apply.AutoSize = $true
    $apply.Text = '변경 적용'
    $layout.Controls.Add($apply, 0, $rowIndex)
    $reset = New-Object Windows.Forms.Button
    $reset.AutoSize = $true
    $reset.Text = 'BabyDoll 기본 모델로 복원'
    $layout.Controls.Add($reset, 1, $rowIndex)
    $apply.add_Click({
        if (-not $state.display -or @('idle','walk','run').Where({ -not [string]$roles[$_].SelectedItem }).Count) {
            [void][Windows.Forms.MessageBox]::Show($dialog, '모델과 idle, walk, run 클립을 지정하세요.')
            return
        }
        $state.result = @{
            file = $state.file; display = $state.display; info = $state.info
            clips = @{}; anchor = [string]$anchor.SelectedItem
            height = [double]$numbers.height.Value; yaw = [double]$numbers.yaw.Value
            groundOffset = [double]$numbers.groundOffset.Value
        }
        foreach ($role in $roles.Keys) { $state.result.clips[$role] = [string]$roles[$role].SelectedItem }
        $dialog.DialogResult = 'OK'
    }.GetNewClosure())
    $reset.add_Click({ $state.result = @{ reset = $true }; $dialog.DialogResult = 'OK' }.GetNewClosure())
    if ($testModel) { $dialog.add_Shown({ $apply.PerformClick() }.GetNewClosure()) }
    try {
        if ($dialog.ShowDialog($form) -eq 'OK') {
            $script:characters[$actor] = $state.result
            Show-References
        }
    } finally { $dialog.Dispose() }
}
function Save-Current {
    if (-not $script:projectFile) { return }
    $data = Invoke-Adapter @{ action = 'save'; projectFile = $script:projectFile; draft = Get-Draft }
    Show-Project $data
    $status.Text = '프로젝트를 저장했습니다.'
}
function Export-Current {
    Save-Current
    $binaries = Join-Path $script:root 'Binaries'
    $parent = Choose-Folder '새 ZOLUP 플레이 폴더를 만들 위치' $binaries
    if (-not $parent) { return }
    $form.UseWaitCursor = $true
    try {
        $result = Invoke-Adapter @{ action = 'export'; projectFile = $script:projectFile; output = $parent }
        $script:exportFolder = $result.output
        $status.Text = '내보내기 완료 · ' + $result.output
    } finally { $form.UseWaitCursor = $false }
}

$form = New-Object Windows.Forms.Form
$form.Text = 'BabyDoll 콘텐츠 에디터'
$form.StartPosition = 'CenterScreen'
$form.Size = [Drawing.Size]::new(960, 820)
$form.MinimumSize = [Drawing.Size]::new(740, 620)
$form.Font = [Drawing.Font]::new('Malgun Gothic', 10)
$form.BackColor = [Drawing.Color]::FromArgb(240, 244, 239)
$body = New-Object Windows.Forms.FlowLayoutPanel
$body.Dock = 'Fill'
$body.AutoScroll = $true
$body.FlowDirection = 'TopDown'
$body.WrapContents = $false
$body.Padding = [Windows.Forms.Padding]::new(20, 13, 20, 12)
$form.Controls.Add($body)
Add-Heading 'BabyDoll 콘텐츠 에디터'
$row = Add-Row
$projectStatus = Add-Label $row 'Gallery를 가져오거나 저장된 프로젝트를 여세요.' 860
$row = Add-Row
$null = Add-Button $row 'Gallery 가져오기' {
    if (-not (Confirm-Discard)) { return }
    $scene = Choose-File 'Gallery 씬 (*.scene.json)|*.scene.json' 'Gallery 씬 가져오기' -initialDirectory (Join-Path $script:root 'Game/Content/BabyDoll/Scenes') -name 'Gallery.scene.json'
    if (-not $scene) { return }
    $project = Choose-File 'BabyDoll 프로젝트 (*.babydoll.json)|*.babydoll.json' '새 프로젝트 저장' -Save -name 'Gallery.babydoll.json'
    if (-not $project) { return }
    $loaded = Invoke-Adapter @{ action = 'import'; projectFile = $project; sceneFile = $scene }
    $script:projectFile = $project
    Show-Project $loaded
}
$null = Add-Button $row '프로젝트 열기' {
    if (-not (Confirm-Discard)) { return }
    $project = Choose-File 'BabyDoll 프로젝트 (*.babydoll.json)|*.babydoll.json' '프로젝트 열기'
    if (-not $project) { return }
    $loaded = Invoke-Adapter @{ action = 'open'; projectFile = $project }
    $script:projectFile = $project
    Show-Project $loaded
}
$null = Add-Button $row 'ZOLUP 폴더 선택' {
    $root = Choose-Folder 'Gallery와 Release 실행 파일을 담은 ZOLUP 폴더' $script:root
    if ($root) { $script:root = $root; $rootStatus.Text = 'ZOLUP · ' + $root }
}
$row = Add-Row
$rootStatus = Add-Label $row ('ZOLUP · ' + $script:root) 860
$editorPanel = New-Object Windows.Forms.FlowLayoutPanel
$editorPanel.FlowDirection = 'TopDown'
$editorPanel.WrapContents = $false
$editorPanel.AutoSize = $true
$editorPanel.Enabled = $false
$body.Controls.Add($editorPanel)
$outerBody = $body
$body = $editorPanel

Add-Heading '문 모델'
$row = Add-Row
$doorChoice = Add-Choice $row
$null = Add-Button $row 'glTF 선택' {
    $file = Choose-File 'glTF 모델 (*.gltf)|*.gltf' '문 외형 교체'
    if ($file) { $script:models[@($script:data.doors)[$doorChoice.SelectedIndex].id] = $file; Show-References }
}
$null = Add-Button $row '원본 복원' {
    $script:models[@($script:data.doors)[$doorChoice.SelectedIndex].id] = ''
    Show-References
}
$modelStatus = Add-Label (Add-Row) '' 860
$modelStatus.AutoEllipsis = $true

Add-Heading '문 효과음'
$row = Add-Row
$cueChoice = Add-Choice $row
[void]$cueChoice.Items.Add('door_open')
[void]$cueChoice.Items.Add('door_close')
$cueChoice.SelectedIndex = 0
$null = Add-Button $row 'WAV 선택' {
    $file = Choose-File 'WAV 효과음 (*.wav)|*.wav' '문 효과음 교체'
    if ($file) { $script:cues[[string]$cueChoice.SelectedItem] = $file; Show-References }
}
$null = Add-Button $row '원본 복원' {
    $script:cues[[string]$cueChoice.SelectedItem] = ''
    Show-References
}
$cueStatus = Add-Label (Add-Row) '' 860
$cueStatus.AutoEllipsis = $true
$doorChoice.add_SelectedIndexChanged({ Show-References })
$cueChoice.add_SelectedIndexChanged({ Show-References })

Add-Heading '플레이 수치'
$fields = @(
    @('stumbleTime', '삐끗 시간 (초)', 0.01, 3, 2, 0.01),
    @('stumbleMashSpeed', '연타 이동 (cm/s)', 1, 680, 0, 1),
    @('gripRecoverRate', '매달리기 회복 (초/초)', 0, 60, 1, 0.1),
    @('lureDistance', '유인 이동 (cm)', 1, 4000, 0, 1),
    @('lureDuration', '유인 시간 (초)', 0.1, 30, 2, 0.1),
    @('approachRoarDistance', '접근 포효 (cm, 0 = 끔)', 0, 3000, 0, 1)
)
for ($i = 0; $i -lt $fields.Count; $i++) {
    if ($i % 2 -eq 0) { $row = Add-Row }
    $key, $label, $minimum, $maximum, $decimals, $increment = $fields[$i]
    $null = Add-Label $row $label 210
    $value = New-Object Windows.Forms.NumericUpDown
    $value.Width = 100
    $value.DecimalPlaces = $decimals
    $value.Minimum = $minimum
    $value.Maximum = $maximum
    $value.Increment = $increment
    $row.Controls.Add($value)
    $script:settings[$key] = $value
}

Add-Heading '캐릭터 모델과 클립'
$characterStatus = @{}
$row = Add-Row
$null = Add-Button $row '플레이어 편집' { Show-CharacterEditor 'player' }
$characterStatus.player = Add-Label $row '' 365
$row = Add-Row
$null = Add-Button $row '스티치 편집' { Show-CharacterEditor 'stitch' }
$characterStatus.stitch = Add-Label $row '' 365

$row = Add-Row
$saveButton = Add-Button $row '프로젝트 저장' { Save-Current }
$null = Add-Button $row 'Gallery 다시 가져오기' {
    Save-Current
    $scene = Choose-File 'Gallery 씬 (*.scene.json)|*.scene.json' '새 Gallery 기반 적용' -initialDirectory (Join-Path $script:root 'Game/Content/BabyDoll/Scenes')
    if (-not $scene) { return }
    Show-Project (Invoke-Adapter @{ action = 'reimport'; projectFile = $script:projectFile; sceneFile = $scene })
    $status.Text = '새 씬에 기존 편집을 배치 ID 기준으로 적용했습니다.'
}
$null = Add-Button $row 'ZOLUP 내보내기' { Export-Current }
$null = Add-Button $row 'Play in ZOLUP' {
    $script:exportFolder = $null
    Export-Current
    if ($script:exportFolder) {
        $null = Invoke-Adapter @{ action = 'play'; output = $script:exportFolder }
        $status.Text = 'ZOLUP 실행 · ' + $script:exportFolder
    }
}
$body = $outerBody
$status = Add-Label (Add-Row) '플레이용 내보내기는 새 폴더에 생성됩니다.' 860
$status.AutoEllipsis = $true
$form.add_FormClosing({ param($sender, $eventArgs) if (-not (Confirm-Discard)) { $eventArgs.Cancel = $true } })

if ($SmokeTest) {
    $sample = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString() + '.babydoll.json')
    try {
        $script:projectFile = $sample
        Show-Project (Invoke-Adapter @{ action = 'import'; projectFile = $sample })
        $form.Show()
        [Windows.Forms.Application]::DoEvents()
        if (-not $editorPanel.Enabled -or $doorChoice.Items.Count -lt 1 -or $script:settings.Count -ne 6) { throw 'Editor controls did not initialize.' }
        $script:settings['stumbleTime'].Value = 0.45
        Show-CharacterEditor 'player' (Join-Path $repo 'Game/Content/Characters/XBot/XBot.gltf')
        Show-CharacterEditor 'stitch' (Join-Path $repo 'Game/Content/BabyDoll/Scissorman/Scissorman.gltf')
        $saveButton.PerformClick()
        $reopened = Invoke-Adapter @{ action = 'open'; projectFile = $sample }
        if ($reopened.values.stumbleTime -ne 0.45 -or $reopened.characters.player.bindings.clips.walk -ne 'Walk' -or
            $reopened.characters.stitch.bindings.clips.walk -ne 'Scissorman_Walk') { throw 'Editor did not persist tuning and both character bindings.' }
        $form.Close()
        Write-Output 'BabyDoll editor UI smoke test passed.'
    } finally { if (Test-Path -LiteralPath $sample) { [IO.File]::Delete($sample) } }
} else {
    [void]$form.ShowDialog()
}
