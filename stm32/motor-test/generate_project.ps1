$source = Join-Path $PSScriptRoot '..\main\smart-pill-box.uvprojx'
$destination = Join-Path $PSScriptRoot 'X28S_Motor_Test.uvprojx'
$project = [IO.File]::ReadAllText($source)
$groups = [regex]::Matches($project, '(?s)<Group>.*?</Group>')

for ($groupIndex = $groups.Count - 1; $groupIndex -ge 0; $groupIndex--) {
    $group = $groups[$groupIndex]
    $name = [regex]::Match($group.Value, '<GroupName>([^<]+)</GroupName>').Groups[1].Value
    if ($name -notin @('start', 'user', 'library')) {
        $project = $project.Remove($group.Index, $group.Length)
        continue
    }

    $block = $group.Value
    $files = [regex]::Matches($block, '(?s)<File>.*?</File>')
    for ($fileIndex = $files.Count - 1; $fileIndex -ge 0; $fileIndex--) {
        $file = $files[$fileIndex]
        $fileName = [regex]::Match($file.Value, '<FileName>([^<]+)</FileName>').Groups[1].Value
        $keep = ($name -eq 'start' -and $fileName -in @('core_cm3.c', 'core_cm3.h', 'startup_stm32f10x_hd.s', 'system_stm32f10x.c', 'system_stm32f10x.h', 'stm32f10x.h')) -or
                ($name -eq 'library' -and ($fileName -like '*.h' -or $fileName -in @('stm32f10x_gpio.c', 'stm32f10x_rcc.c', 'stm32f10x_usart.c', 'stm32f10x_tim.c'))) -or
                ($name -eq 'user' -and $fileName -in @('main.c', 'stm32f10x_conf.h'))
        if (-not $keep) { $block = $block.Remove($file.Index, $file.Length) }
    }
    $project = $project.Remove($group.Index, $group.Length).Insert($group.Index, $block)
}

$project = $project.Replace('<TargetName>Target 1</TargetName>', '<TargetName>X28S Motor Test</TargetName>')
$project = $project.Replace('<OutputDirectory>.\Objects\</OutputDirectory>', '<OutputDirectory>.\Objects\</OutputDirectory>')
$project = $project.Replace('<OutputName>Project</OutputName>', '<OutputName>X28S_Motor_Test</OutputName>')
$project = $project.Replace('<IncludePath>.\library;.\start;.\user;.\user\app;.\user\bsp;.\system</IncludePath>',
                            '<IncludePath>.\library;.\start;.\user</IncludePath>')
$project = [regex]::Replace($project, '(?m)^[ \t]+(?=\r?$)', '')

[IO.File]::WriteAllText($destination, $project, [Text.UTF8Encoding]::new($false))
Write-Output $destination
