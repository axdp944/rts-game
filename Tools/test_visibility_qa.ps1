param(
    [string]$EngineRoot = 'C:/Epic/UE_5.8/Engine',
    [string[]]$Cases = @('Open', 'Compound', 'Smoke', 'Ridge', 'Treeline', 'Cover', 'Ambush', 'CASWoods', 'CASSmoke', 'Air', 'Reports', 'Roof', 'Located', 'Wipe', 'PostureDefensive', 'PostureTactical', 'PostureStealth', 'PostureAggressive',
        'BoundSolo', 'BoundForced', 'BoundPair', 'BoundSupport', 'BoundWithdraw', 'BoundRetreat', 'BoundInterrupt', 'BoundDash', 'BoundDirect',
        'BoundLong', 'BoundPairLong', 'BoundCover', 'BoundPairCover', 'LostLeft', 'LostRight', 'Renew', 'Leadership', 'Orders', 'RangeClose', 'RangeCover', 'Cadence', 'ScreenMove', 'SpreadTactical', 'SpreadAggressive', 'SpreadDefensive', 'Reload', 'House', 'HouseCombat')
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$project = Join-Path $root 'ModernCombatRTS.uproject'
$editor = Join-Path $EngineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$scenarios = @(
    # Name, tactical distance, terrain sightline, Allied contact, Taliban contact
    ,@('Open', 200, 1, 1, 1)
    ,@('Open', 250, 1, 1, 0)
    ,@('Open', 350, 1, 1, 0)
    ,@('Leadership', 120, 1, 0, 0)
    ,@('Cadence', 120, 1, 1, 1)
    ,@('RangeClose', 250, 1, 1, 1)
    ,@('RangeCover', 250, 1, 0, 0)
    ,@('ValleyPatrol', 0)
    ,@('SpreadTactical', 120, 1, 1, 1)
    ,@('SpreadAggressive', 120, 1, 1, 1)
    ,@('SpreadDefensive', 120, 1, 1, 1)
    ,@('House', 24, 1, 1, 1)
    ,@('HouseCombat', 75, 1, 1, 1)
    ,@('Reload', 120, 1, 1, 1)
    ,@('ScreenMove', 120, 1, 1, 1)
    ,@('Orders', 120, 1, 0, 0)
    ,@('Renew', 250, 1, 1, 0)
    ,@('LostLeft', 250, 1, 1, 0)
    ,@('LostRight', 250, 1, 1, 0)
    ,@('Open', 351, 1, 0, 0)
    ,@('Compound', 24, 0, 0, 0)
    ,@('Smoke', 8, 1, 1, 1)
    ,@('Smoke', 20, 1, 0, 0)
    ,@('Ridge', 240, 0, 0, 0)
    ,@('Treeline', 190, 1, 0, 0)
    ,@('Cover', 120, 1, 1, 1)
    ,@('Ambush', 120, 1, 0, 1)
    ,@('CASWoods', 120, 1, 1, 0)
    ,@('CASSmoke', 120, 1, 0, 0)
    ,@('Air', 120, 0, 1, 1)
    ,@('Reports', 120, 1, 1, 1)
    ,@('Roof', 120, 0, 0, 0)
    # ALPHA 1 rolls a 1.95 s cycle. Authorizing the shot exposes Defensive at 160 m, but Stealth stays below threshold.
    ,@('PostureDefensive', 160, 1, 1, 1, 0, '2.535')
    ,@('PostureTactical', 160, 1, 1, 1, 1, '1.950')
    ,@('PostureStealth', 160, 1, 1, 0, 0, '1.950')
    ,@('PostureAggressive', 160, 1, 1, 1, 1, '1.404')
    ,@('BoundLong', 120, 1, 0, 0)
    ,@('BoundPairLong', 120, 1, 0, 0)
    ,@('BoundCover', 40, 1, 0, 0)
    ,@('BoundPairCover', 40, 1, 0, 0)
    ,@('BoundDash', 40, 1, 0, 0)
    ,@('BoundDirect', 40, 1, 0, 0)
    ,@('BoundSolo', 40, 1, 0, 0)
    ,@('BoundForced', 40, 1, 0, 0)
    ,@('BoundPair', 40, 1, 0, 0)
    ,@('BoundSupport', 40, 1, 0, 0)
    ,@('BoundWithdraw', 40, 1, 0, 0)
    ,@('BoundRetreat', 40, 1, 0, 0)
    ,@('BoundInterrupt', 40, 1, 0, 0)
    ,@('Wipe', 120, 1, 0, 1)
    ,@('Located', 120, 1, 0, 1)
)
foreach ($posture in 'Tactical','Defensive','Aggressive','Stealth') {
    $scenarios += ,@("Cross$posture", 140, 1)
    $scenarios += ,@("CrossSupport$posture", 140, 1)
}
if ($Cases | Where-Object { $_ -notin ($scenarios | ForEach-Object { $_[0] }) }) {
    throw 'Unknown visibility scenario'
}
$frozen = $null
foreach ($scenario in $scenarios) {
    $name, $metres, $clear, $blue, $red, $initiates, $interval = $scenario
    if ($name -notin $Cases) { continue }
    if ($name -eq 'ValleyPatrol') {
        $log = Join-Path $root 'Saved/Logs/ValleyPatrol.log'
        & $editor $project /Game/Maps/NaturalValley -game -nullrhi -nosound -unattended -nosplash -fixedseed -benchmark -fps=30 -seconds=80 "-abslog=$log" -ValleyPatrol | Out-Null
        if ($LASTEXITCODE) { throw "Patrol failed to run. See $log" }
        $trace = Get-Content -Raw -LiteralPath $log
        if ($trace -notmatch 'LoadMap: /Game/Maps/NaturalValley' -or $trace -notmatch 'LogExit: Exiting' -or
            $trace -notmatch 'ValleyPatrol t=1\.\d unit=ALPHA 2 .*moving=1' -or
            $trace -notmatch 'RIVERFRONT_VOLLEY' -or $trace -notmatch 'RIVERFRONT_SUPPRESS_START' -or
            $trace -notmatch 'ValleyPatrol t=79\.\d unit=ALPHA 1 x=-148.0 y=20.0 .*moving=0' -or
            $trace -notmatch 'ValleyPatrol t=79\.\d unit=ALPHA 2 x=-148.0 y=-55.0 .*moving=0') {
            throw "Expected flank, contact, suppression and completed withdrawal. See $log"
        }
        Write-Output 'PASS ValleyPatrol Natural Valley'
        continue
    }
    $log = Join-Path $root "Saved/Logs/Visibility-$name-$metres.log"
    $seconds = if ($name -like 'House*') { 22 } elseif ($name -like 'Spread*') { 50 } elseif ($name -eq 'Reload') { 14 } elseif ($name -like 'Cross*') { 60 } elseif ($name -eq 'ScreenMove') { 23 } elseif ($name -eq 'Cadence') { 29 } elseif ($name -eq 'RangeClose') { 65 } elseif ($name -eq 'RangeCover') { 35 } elseif ($name -like 'CAS*') { 32 } elseif ($name -eq 'Reports') { 35 } elseif ($name -eq 'Leadership') { 29 } elseif ($name -eq 'Orders') { 23 } elseif ($name -eq 'Renew') { 19 } elseif ($name -like 'Lost*') { 14 } elseif ($name -like 'Bound*Long') { 70 } elseif ($name -like 'Bound*') { 30 } else { 9 }
    & $editor $project /Game/Maps/VisibilityQA -game -nullrhi -nosound -unattended -nosplash -fixedseed -benchmark -fps=30 "-seconds=$seconds" "-abslog=$log" "-VisibilityCase=$name" "-VisibilityMetres=$metres" | Out-Null
    if ($LASTEXITCODE) { throw "$name failed to run. See $log" }
    $trace = Get-Content -Raw -LiteralPath $log
    if ($name -like 'House*') {
        if ($trace -notmatch 'HOUSE_CAPACITY floors=0,1,2 fourthRejected=1 blocked=1' -or $trace -notmatch 'LogExit: Exiting') {
            throw "House capacity or placement failed. See $log"
        }
        if ($name -eq 'House') {
            foreach ($expected in @('HOUSE_WINDOWS open=12 doorBlocked=1','HOUSE_FLOOR level=1 shooters=[1-6] sides=4', 'HOUSE_FLOOR level=2 shooters=[1-6] sides=4','HOUSE_FLOOR level=3 shooters=[1-6] sides=4',
                'HOUSE_TEST t=2 small=0\.16 blast=0\.30 solid=1','HOUSE_ORDER frag=1','HOUSE_ROOF solid=1 marksman=1 small=0\.30 blast=0\.74','HOUSE_FRAG windowZ=',
                'HAND_GRENADE_DETONATE affected=1','HOUSE_TEST t=9 small=0\.2[5-9] blast=0\.3[7-9] solid=0',
                'HOUSE_DAMAGE kind=1 section=13 .*stage=1','HOUSE_DAMAGE kind=3 section=1 .*stage=3',
                'HOUSE_DAMAGE kind=5 .*stage=5','HOUSE_DAMAGE kind=8 .*stage=5',
                'HOUSE_PROGRESS bullet=2 grenade=4 at=5 mortar=5 rocket=5 deck=3.1',
                'HOUSE_WATCH front=5 ready=[45] corner=1','HOUSE_BODIES down=12 floating=0',
                'HOUSE_DAMAGE kind=4 section=28 ','HOUSE_DAMAGE kind=9 .*collapse=1','HOUSE_END clear=1 walk=1 occupants=0')) {
                if ($trace -notmatch $expected) { throw "Missing $expected. See $log" }
            }
        } elseif ($trace -notmatch 'HOUSE_AIM level=2 section=(1[2-9]|2[0-3]) ' -or
            $trace -notmatch 'HOUSE_AIM level=3 section=(2[4-9]|3[0-9]|4[0-4]) ' -or
            $trace -notmatch 'HOUSE_ALLIED roof=1 stations=11 mixedRejected=1' -or $trace -notmatch 'HOUSE_LIVE floor0=[\d.]+ floor1=[\d.]+ roof=[\d.]+ allied=[\d.]+ held=3') {
            throw "Expected Allied roof placement and an exchange of fire from all three levels. See $log"
        }
        Write-Output "PASS $name $metres m"
        continue
    }
    if ($name -eq 'Reload' -and ($trace -notmatch 'reload t=9 active=[1-9]' -or
        $trace -notmatch 'reload t=12 active=0' -or $trace -match 'round squad=ALPHA 1 t=9\.')) {
        throw "Expected a magazine change, no shots in the lull, and recovery. See $log"
    }
    if ($name -like 'Spread*') {
        $spread = [regex]::Match($trace, 'spread t=24 protected=(\d+) flank=([\d.]+)')
        if (!$spread.Success) { throw "Missing spread sample. See $log" }
        $protected = [int]$spread.Groups[1].Value
        $flank = [double]$spread.Groups[2].Value
        Write-Output "$name protected shooters=$protected outer flank=$flank m"
        if ($name -ne 'SpreadDefensive' -and ($protected -lt 9 -or $flank -lt 14)) {
            throw "Expected working firing positions beyond the original 13.5 m search. See $log"
        }
        if ($name -ne 'SpreadDefensive') {
            $held = 0
            foreach ($start in [regex]::Matches($trace, 'hold t=24 soldier=(\d+) x=([-\d.]+) y=([-\d.]+) sight=1')) {
                $id = $start.Groups[1].Value
                $end = [regex]::Match($trace, "hold t=40 soldier=$id x=([-\d.]+) y=([-\d.]+) sight=0")
                if (!$end.Success) { throw "Expected smoke to break personal sight. See $log" }
                $dx = [double]$end.Groups[1].Value - [double]$start.Groups[2].Value
                $dy = [double]$end.Groups[2].Value - [double]$start.Groups[3].Value
                if ($dx*$dx + $dy*$dy -gt 1.0) { throw "Soldier $id left cover during smoke. See $log" }
                $held++
            }
            if ($held -ne 11) { throw "Missing hold samples. See $log" }
        }
        if ($name -eq 'SpreadDefensive' -and $trace -match 'ANGLE_ASSIGN') {
            throw "Defensive left its position. See $log"
        }
    }
    if ($name -eq 'ScreenMove' -and ($trace -notmatch 'screen completed=1 smoke=1' -or
        $trace -notmatch 'SMOKE_GRENADE_THROW squad=ALPHA 1' -or $trace -notmatch 'RIVERFRONT_SMOKE_IGNITE')) {
        throw "Expected a smoke screen and completed movement. See $log"
    }
    if ($name -like 'Cross*') {
        $end = [regex]::Match($trace, 'crossing t=59\.\d progress=([-\d.]+) living=(\d+) pressure=[\d.]+ smoke=(\d+) redLiving=(\d+)')
        $first = [regex]::Match($trace, 'round squad=CINDER 2 t=([\d.]+)')
        $spotted = [regex]::Match($trace, 't=([\d.]+) observer=CINDER 2 target=ALPHA 1 .*seen=1')
        if (!$end.Success -or $trace -notmatch 'LoadMap: /Game/Maps/VisibilityQA' -or
            $trace -notmatch 'crossing start=1 ambush=1 trigger=75m' -or
            $trace -notmatch 'RIVERFRONT_NATURAL_VALLEY_READY' -or $trace -notmatch 'LogExit: Exiting' -or
            ($name -like 'CrossSupport*' -and $trace -notmatch 'SUPPRESS_START squad=ALPHA 3')) {
            throw "Incomplete ambush crossing. See $log"
        }
        Write-Output "PASS $name spotted=$($spotted.Groups[1].Value) firstFire=$($first.Groups[1].Value) $($end.Value)"
        continue
    }
    if ($name -eq 'Cadence') {
        $volleys = [regex]::Matches($trace, 'cadence squad=ALPHA 1 t=([\d.]+) aimed=(\d) queued=(\d+)')
        $previous = -10.0
        $modes = ''
        foreach ($volley in $volleys) {
            $time = [double]$volley.Groups[1].Value
            $gap = [Math]::Round(($time - $previous), 3)
            # ALPHA 1's tactical cycle is 1.95 s. Observation runs at 10 Hz.
            if ($previous -ge 0 -and ($gap -lt 1.949 -or $gap -gt 2.10)) {
                throw "Unexpected interval $gap at $time seconds. See $log"
            }
            $modes += $volley.Groups[2].Value
            $previous = $time
        }
        if ($modes -notmatch '^1{3,}0{3,}1{3,}$') { throw "Missing fire transition. See $log" }
        # Compare equal eight-second windows. Allow for random machine-gun bursts.
        $counts = @(0, 0, 0)
        foreach ($shot in [regex]::Matches($trace, 'round squad=ALPHA 1 t=([\d.]+) area=(\d)')) {
            $time = [double]$shot.Groups[1].Value
            if ($time -ge 1 -and $time -lt 9) { $counts[0]++ }
            if ($time -ge 10 -and $time -lt 18) {
                if ($shot.Groups[2].Value -ne '1') { throw "Aimed shot through smoke. See $log" }
                $counts[1]++
            }
            if ($time -ge 20 -and $time -lt 28) { $counts[2]++ }
        }
        if ($counts -contains 0 -or $counts[1] -gt ($counts[0] + $counts[2])) {
            throw "Unexpected rounds before, during and after smoke ($counts). See $log"
        }
        Write-Output "Rounds per eight seconds before, during and after smoke ($counts)"
    }
    if ($name -like 'Range*') {
        $protected = [int]($name -eq 'RangeCover')
        if ($trace -notmatch "range t=6\.\d distance=250\.0 personal=0 direct=0 area=1 moving=0 covered=$protected" -or
            $trace -match 'personal=0 direct=1' -or
            ($name -eq 'RangeCover' -and ($trace -match 'RANGE_MOVE|direct=1|area=\d moving=1' -or
                [regex]::Matches($trace, 'SUPPRESS_START squad=CINDER 2').Count -lt 2)) -or
            ($name -eq 'RangeClose' -and ($trace -notmatch 'RANGE_MOVE squad=CINDER 2 .*step=[1-9]' -or
                $trace -notmatch 'personal=1 direct=1'))) {
            throw "Unexpected response beyond rifle range. See $log"
        }
        foreach ($sample in [regex]::Matches($trace, 'distance=([\d.]+) personal=1 direct=1')) {
            if ([double]$sample.Groups[1].Value -gt 200) { throw "Aimed fire authorized beyond 200 m. See $log" }
        }
    }
    if ($name -like 'CAS*') {
        $seen = $trace -match 'observer=VIPER 1 target=CINDER [23] .*seen=1'
        $both = $trace -match 'observer=VIPER 1 target=CINDER 2 .*seen=1' -and
            $trace -match 'observer=VIPER 1 target=CINDER 3 .*seen=1'
        $shot = $trace -match 'RIVERFRONT_APACHE_(HYDRA_SALVO|CHAINGUN|HELLFIRE_LAUNCH)'
        if ($trace -notmatch 'RIVERFRONT_CAS_ON_STATION' -or
            $trace -match 'observer=ALPHA 1 target=CINDER [23] .*seen=1' -or
            ($name -eq 'CASWoods' -and (!$both -or !$shot)) -or
            ($name -eq 'CASSmoke' -and ($seen -or $shot -or $trace -notmatch 'reason=NO_VISUAL' -or
                $trace -notmatch 'APACHE_FLIGHT t=1[78]\.'))) {
            throw "Unexpected Apache search or weapons release. See $log"
        }
    }
    if ($name -eq 'Air') {
        $live = [regex]::Match($trace, 'air t=1 thermal=1 memory=0 personal=1 pressure=2 fix=([^\r\n]+) moved=0')
        $fix = [regex]::Escape($live.Groups[1].Value)
        if (!$live.Success -or
            $trace -notmatch "air t=4 thermal=1 memory=1 personal=0 pressure=0 fix=$fix moved=1" -or
            $trace -notmatch "air t=8 thermal=1 memory=0 personal=0 pressure=0 fix=$fix moved=1") {
            throw "Unexpected thermal observation, pressure estimate or frozen location. See $log"
        }
    }
    if ($name -eq 'Leadership') {
        $morale = @{}
        foreach ($time in 4,18,28) {
            foreach ($unit in 0,1) {
                $changing = [int]($time -eq 4)
                $sample = [regex]::Match($trace, "leadership t=$time squad=$unit leader=6 changing=$changing support=$unit morale=([\d.]+) pressure=([\d.]+)")
                if (!$sample.Success) { throw "Unexpected command or support at $time seconds. See $log" }
                $morale["$time-$unit"] = [double]$sample.Groups[1].Value
                if ($time -eq 28 -and [double]$sample.Groups[2].Value -gt 0.01) { throw "Pressure persisted after regrouping. See $log" }
            }
        }
        if ($trace -notmatch 'former=0 acting=1' -or $trace -notmatch 'former=1 acting=6' -or
            $morale['18-1'] -le $morale['18-0'] -or $morale['28-0'] -le $morale['18-0'] -or
            $morale['28-1'] - $morale['18-1'] -le $morale['28-0'] - $morale['18-0']) {
            throw "Unexpected leadership or morale recovery. See $log"
        }
    }
    if ($name -eq 'Orders' -and ($trace -notmatch 'orders refused=1 withdrawing=1 pinned=1' -or
        $trace -notmatch 'withdrawal=1' -or $trace -notmatch 'BOUND_END .*retreat=0')) {
        throw "Expected refusal and completed withdrawal. See $log"
    }
    if ($name -eq 'Renew') {
        $centers = [regex]::Matches($trace, 'VisibilityQA area squad=ALPHA 1 age=[0-9.]+ radius=5\.5 .*center=([^\r\n]+)')
        if ($centers.Count -lt 2 -or $centers[0].Groups[1].Value -eq $centers[-1].Groups[1].Value -or
            $trace -match 'VisibilityQA tracking failure' -or
            $trace -notmatch '(?s)radius=11\.0.*VisibilityQA located estimate=.*radius=5\.5.*radius=18\.0.*VisibilityQA renewed age=10\.[0-9]+ active=0') {
            throw "Return fire did not refresh the estimate and timer. See $log"
        }
    }
    if ($name -like 'Lost*') {
        $sample = [regex]::Match($trace, 'VisibilityQA (frozen=.*? aim=.*?) displacement=(-?[\d.]+)')
        # The target must move beyond the 5.5 m beaten zone in the expected direction.
        $sign = if ($name -eq 'LostLeft') { -1 } else { 1 }
        if (!$sample.Success -or $sign * [double]$sample.Groups[2].Value -le 5.5 -or
            ($frozen -and $frozen -ne $sample.Groups[1].Value) -or $trace -match 'VisibilityQA tracking failure' -or
            $trace -notmatch 'RIVERFRONT_SUPPRESS_RELOAD squad=ALPHA 1') {
            throw "Unexpected contact after displacement for $name. See $log"
        }
        foreach ($radius in '5.5','8.0','11.0','14.0','18.0') {
            if ($trace -notmatch "VisibilityQA area squad=ALPHA 1 age=[0-9.]+ radius=$([regex]::Escape($radius)) ") {
                throw "Missing suppression radius $radius in $log"
            }
        }
        $frozen = $sample.Groups[1].Value
    }
    if ($name -eq 'BoundDirect') {
        if ($trace -match 'BOUND_LEG' -or $trace -notmatch 'BOUND_DIRECT_COMPLETE') {
            throw "Direct move did not reach the destination. See $log"
        }
    } elseif ($name -like 'Bound*') {
        $paired = [int]($name -like 'BoundPair*' -or $name -eq 'BoundSupport')
        $legs = [regex]::Matches($trace, 'BOUND_LEG (ALPHA [12]) mover=(\w+) progress=([\d.]+)')
        if ($legs.Count -eq 0) { throw "No movement for $name. See $log" }
        $first = [double]$legs[0].Groups[3].Value
        $initial = if ($paired) { 18 } else { 14 }
        if ($name -like '*Long' -and ($first -lt $initial + 10 -or $legs.Count -gt 6)) {
            throw "Long open crossing used short bounds. See $log"
        }
        if ($name -like '*Cover' -and ($first -lt $initial + 7 -or $first -gt $initial + 10)) {
            throw "Squad passed up the wall beyond the normal stop. See $log"
        }
        if ($paired) {
            for ($i = 1; $i -lt $legs.Count; ++$i) {
                $previous = [double]$legs[$i-1].Groups[3].Value
                if ($legs[$i].Groups[1].Value -eq $legs[$i-1].Groups[1].Value -or
                    ($previous -lt $metres -and [double]$legs[$i].Groups[3].Value -le $previous)) {
                    throw "Squads failed to leapfrog. See $log"
                }
            }
        }
        $retreat = [int]($name -eq 'BoundRetreat')
        if ($trace -match 'Bound simultaneous advance|Bound missing partner' -or
            ($name -in 'BoundSolo','BoundPair' -and $first -ne $initial) -or
            ($name -eq 'BoundPair' -and $legs.Count -ne 3) -or
            ($name -eq 'BoundDash' -and $trace -notmatch 'BOUND_DASH') -or
            $trace -notmatch "BOUND_END .*paired=$paired retreat=$retreat" -or
            ($name -in 'BoundSolo','BoundForced','BoundWithdraw','BoundInterrupt' -and $trace -notmatch '(?s)mover=BRAVO.*mover=ALPHA.*mover=BRAVO') -or
            ($name -eq 'BoundSupport' -and $trace -notmatch 'BOUND_WAIT') -or
            ($name -eq 'BoundInterrupt' -and $trace -notmatch 'mover=SQUAD') -or
            ($name -eq 'BoundWithdraw' -and ($trace -notmatch 'withdrawal=1' -or $trace -match 'BOUND_WAIT'))) {
            throw "Unexpected maneuver for $name. See $log"
        }
    }
    if ($trace -notmatch "Visibility QA / $name / $metres\.0 m clear=$clear" -or
        $trace -notmatch 'RIVERFRONT_NATURAL_VALLEY_READY' -or
        $trace -notmatch 'LogExit: Exiting' -or
        ($name -eq 'Reports' -and ($trace -notmatch 'VisibilityQA report age=30\.[01]' -or $trace -match 'observer=CINDER 3 .*seen=1')) -or
        ($name -eq 'Roof' -and $trace -notmatch 'VisibilityQA roof blocked=1') -or
        ($name -like 'Posture*' -and $trace -notmatch "VisibilityQA initiates=$initiates volley=[1-9][0-9]* interval=$([regex]::Escape($interval))") -or
        ($name -eq 'Wipe' -and ($trace -notmatch 'RIVERFRONT_SUPPRESS_WIPE squad=ALPHA 1' -or $trace -match '(?s)RIVERFRONT_SUPPRESS_WIPE squad=ALPHA 1.*RIVERFRONT_SUPPRESS_(START|TICK) squad=ALPHA 1')) -or
        ($name -eq 'Located' -and ($trace -notmatch 'depth=0\.45' -or $trace -notmatch 'VisibilityQA pressure=(1\.|0\.[1-9])' -or $trace -notmatch 'VisibilityQA located estimate=' -or $trace -notmatch 'RIVERFRONT_SUPPRESS_START squad=ALPHA 1')) -or
        [int]($trace -match 'observer=(ALPHA|VIPER) 1 target=CINDER 2 .*seen=1') -ne $blue -or
        [int]($trace -match 'observer=CINDER 2 target=(ALPHA|VIPER) 1 .*seen=1') -ne $red) {
        throw "Unexpected contact or incomplete run for $name at $metres m. See $log"
    }
    Write-Output "PASS $name $metres m"
}
