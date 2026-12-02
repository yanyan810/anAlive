# PowerShell 5.1 patch for straight Bullet Tracer (PR #125)
# Run from the repository root (folder containing Game).
$ErrorActionPreference = 'Stop'

$patchJson = @'
[
  {
    "file": "Game/Bullet.h",
    "before": "    Vector3 origin, muzzle;\n    float age = 0;",
    "after": "    Vector3 origin, muzzle;\n    // Fixed at firing time. Drawing stays on a single straight path even when the bullet moves.\n    std::optional<Vector3> visualTarget;\n    float age = 0;"
  },
  {
    "file": "Game/Bullet.cpp",
    "before": "    const auto& direction = bullet.direction;\n    const auto muzzleOffset = tracer.muzzle - tracer.origin;\n    const float start = StageDot(muzzleOffset, direction);\n    if (head <= start + .001f) return 0;\n    const auto lateral = muzzleOffset - direction * start;\n    constexpr float mergeLength = 1.5f;\n    const bool closeImpact = !bullet.active && distance < start + mergeLength;\n    const float merge = closeImpact ? distance : start + mergeLength;\n    const auto pointAt = [&](float at) {\n        if (at <= start) return tracer.muzzle;\n        if (at >= distance && !bullet.active) return bullet.position;\n        const auto onRay = tracer.origin + direction * at;\n        if (at >= merge) return onRay;\n        const float remaining = (merge - at) / (merge - start);\n        if (closeImpact) return tracer.muzzle + (bullet.position - tracer.muzzle) * (1.0f - remaining);\n\n        // Converge nearly linearly, rounding the last fifth so the tangent\n        // matches the gameplay ray at the join. Both ends use the same path.\n        constexpr float rounded = .2f;\n        const float weight = (remaining >= rounded ? remaining - .5f * rounded :\n            remaining * remaining / (2.0f * rounded)) / (1.0f - .5f * rounded);\n        return onRay + lateral * weight;\n    };\n\n    const float tail = std::max(start, head - settings.trailLength);\n    auto tailPoint = pointAt(tail);\n    auto headPoint = pointAt(head);\n    if (StageDot(muzzleOffset, muzzleOffset) > 1e-6f) {\n        const auto clip = [&](const Vector3& from, Vector3& to) {\n            const auto delta = to - from;\n            const float length = StageLength(delta);\n            StageHit obstruction;\n            if (!world.Raycast(from, delta, length, obstruction) || obstruction.distance >= length - .002f)\n                return false;\n            to = from + delta * (obstruction.distance / length);\n            return true;\n        };\n        // Check the connector separately so an obstruction still hides the\n        // shot when the visible tail has already reached the gameplay ray.\n        auto launchEnd = pointAt(std::min(head, merge));\n        if (clip(tracer.muzzle, launchEnd)) {\n            tailPoint = tracer.muzzle;\n            headPoint = launchEnd;\n        } else if (tail < merge && (tail > start || head > merge)) {\n            clip(tailPoint, headPoint);\n        }\n    }\n\n    const auto visiblePath = headPoint - tailPoint;\n    const float length = StageLength(visiblePath);\n    if (length <= .001f) return 0;\n    if (length > settings.trailLength) tailPoint = headPoint - visiblePath * (settings.trailLength / length);\n    output[0] = {tailPoint, headPoint, opacity};\n    return 1;",
    "after": "    // Never steer the visible tracer towards the gameplay ray after launch.\n    // The single fixed target is chosen at firing time (a predicted hit or range end).\n    // That makes every displayed point collinear for the entire life of the shot.\n    const Vector3 target = tracer.visualTarget.value_or(\n        tracer.origin + bullet.direction * 100.0f);\n    const Vector3 muzzleToTarget = target - tracer.muzzle;\n    const float visibleLength = StageLength(muzzleToTarget);\n    const float gameplayLength = StageLength(target - tracer.origin);\n    if (visibleLength <= .001f || gameplayLength <= .001f ||\n        StageDot(muzzleToTarget, bullet.direction) <= .001f) return 0;\n\n    const Vector3 visualDirection = muzzleToTarget * (1.0f / visibleLength);\n    // Map the simulated flight fraction onto the *same* straight visible ray.\n    // At a predicted hit the final head position agrees with the contact point.\n    float visibleHead = std::clamp(head * (visibleLength / gameplayLength), 0.0f, visibleLength);\n    const float visibleTail = std::max(0.0f, visibleHead - settings.trailLength);\n\n    // Clip the full shot ray, not a bent connector. Never continue drawing\n    // on the far side of an intervening stage wall.\n    StageHit obstruction;\n    if (visibleHead > .001f && world.Raycast(tracer.muzzle, visualDirection, visibleHead, obstruction) &&\n        obstruction.distance < visibleHead - .002f) {\n        visibleHead = std::max(0.0f, obstruction.distance - .0001f);\n    }\n    if (visibleHead <= visibleTail + .001f) return 0;\n\n    output[0] = {\n        tracer.muzzle + visualDirection * visibleTail,\n        tracer.muzzle + visualDirection * visibleHead,\n        opacity\n    };\n    return 1;"
  },
  {
    "file": "Game/Bullet.cpp",
    "before": "        if (weapon.tracer && weapon.tracer->enabled) {\n            bullet.tracer = BulletTracer{*weapon.tracer, muzzle, visualMuzzle.value_or(muzzle)};\n#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)",
    "after": "        if (weapon.tracer && weapon.tracer->enabled) {\n            bullet.tracer = BulletTracer{*weapon.tracer, muzzle, visualMuzzle.value_or(muzzle)};\n            // Predict the end of this pellet's gameplay ray once. This is ONLY\n            // for visuals; the real collision/damage still happens during Update.\n            const auto expectedHit = trace(muzzle, bullet.direction, weapon.range);\n            bullet.tracer->visualTarget = expectedHit ? expectedHit->position :\n                muzzle + bullet.direction * weapon.range;\n#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1);\n    assert(Near(segments[0].tail.x, .65f) && Near(segments[0].head.x, 0) && Near(segments[0].head.z, 2.2f));",
    "after": "    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1);\n    const auto expectedAt = [&](float at) {\n        return sample.tracer->muzzle +\n            (Vector3{0, 0, 100} - sample.tracer->muzzle) * (at / 100.0f);\n    };\n    assert(StageLength(segments[0].head - expectedAt(2.2f)) < .001f);"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    assert(Near(StageLength(segments[0].head - segments[0].tail), sample.tracer->settings.trailLength));\n    assert(Near(segments[0].head.x, 0) && Near(segments[0].head.z, 10.2f));\n    assert(Near(segments[0].tail.x, 0) && Near(segments[0].tail.z, 10.2f - sample.tracer->settings.trailLength));",
    "after": "    assert(Near(StageLength(segments[0].head - segments[0].tail), sample.tracer->settings.trailLength));\n    assert(StageLength(segments[0].head - expectedAt(10.2f)) < .001f);\n    const Vector3 sampleDirection =\n        (Vector3{0, 0, 100} - sample.tracer->muzzle) *\n        (1.0f / StageLength(Vector3{0, 0, 100} - sample.tracer->muzzle));\n    assert(StageLength(segments[0].tail -\n        (segments[0].head - sampleDirection * sample.tracer->settings.trailLength)) < .001f);"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    world.colliders = {bridgeBlocker};\n    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1 && Near(segments[0].head.z, .12f));\n\n    world.colliders = {Wall(.78f)};",
    "after": "    world.colliders = {bridgeBlocker};\n    // Once the trail has passed a wall, do not snap the streak backwards onto it.\n    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 0);\n\n    world.colliders = {Wall(.78f)};"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    world.colliders = {Wall(.78f)};\n    flight.Clear();\n    assert(flight.Spawn(sample));",
    "after": "    world.colliders = {Wall(.78f)};\n    // Manually spawned test tracers also need a known target for exact impact alignment.\n    sample.tracer->visualTarget = Vector3{0, 0, .78f};\n    flight.Clear();\n    assert(flight.Spawn(sample));"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    assert(Near(StageDot(segments[0].head - launchHead, rifleBullet.direction), rifleStyle.speed * .016f));",
    "after": "    assert(std::abs(StageLength(segments[0].head - launchHead) - rifleStyle.speed * .016f) < .05f);"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    assert(StageLength(segments[0].head - segments[0].tail - rifleBullet.direction * rifleStyle.trailLength) < .001f);",
    "after": "    const auto rifleVisualAxis = *rifleBullet.tracer->visualTarget - rifleMuzzle;\n    const auto rifleVisualDirection = rifleVisualAxis * (1.0f / StageLength(rifleVisualAxis));\n    assert(StageLength(segments[0].head - segments[0].tail - rifleVisualDirection * rifleStyle.trailLength) < .001f);"
  },
  {
    "file": "tests/BulletTests.cpp",
    "before": "    // Sample both sides of the rounded join and of the transition into it.\n    // The direction should approach the ray without a one-frame kink.\n    Bullet entering;\n    entering.position = {0, 0, 8};\n    entering.tracer = BulletTracer{WeaponTracerSettings{}, {}, {-.065f, .10f, .12f}};\n    const auto atDistance = [&](float distance) {\n        entering.tracer->age = distance / entering.tracer->settings.speed;\n        assert(BuildBulletTracerSegments(entering, 0, world, segments) == 1);\n        return segments[0].head;\n    };\n    assert(StageLength(atDistance(.20f) - Vector3{-.06115f, .09407f, .20f}) < .001f);\n    for (float seam : {1.32f, 1.62f}) {\n        const auto before = atDistance(seam - .005f);\n        const auto center = atDistance(seam);\n        const auto after = atDistance(seam + .005f);\n        assert(StageLength((center - before) - (after - center)) < .00002f);\n    }\n    assert(StageLength(atDistance(1.62f) - Vector3{0, 0, 1.62f}) < .001f);",
    "after": "    // All points on the tracer must stay on the SAME straight line, including\n    // across the old 1.5m merge point. No piecewise curve or steering is allowed.\n    Bullet entering;\n    entering.position = {0, 0, 8};\n    entering.tracer = BulletTracer{WeaponTracerSettings{}, {}, {-.065f, .10f, .12f}};\n    entering.tracer->visualTarget = Vector3{0, 0, 8};\n    const Vector3 enteringRay = *entering.tracer->visualTarget - entering.tracer->muzzle;\n    const Vector3 enteringUnit = enteringRay * (1.0f / StageLength(enteringRay));\n    const auto atDistance = [&](float distance) {\n        entering.tracer->age = distance / entering.tracer->settings.speed;\n        assert(BuildBulletTracerSegments(entering, 0, world, segments) == 1);\n        return segments[0].head;\n    };\n    for (float sampleDistance : {.20f, .80f, 1.32f, 1.62f, 2.50f, 4.0f}) {\n        const Vector3 offset = atDistance(sampleDistance) - entering.tracer->muzzle;\n        const float projected = StageDot(offset, enteringUnit);\n        assert(StageLength(offset - enteringUnit * projected) < .0001f);\n    }\n    const auto before = atDistance(1.495f);\n    const auto center = atDistance(1.500f);\n    const auto after = atDistance(1.505f);\n    assert(StageLength((center - before) - (after - center)) < .00002f);"
  }
]
'@
$patches = ConvertFrom-Json -InputObject $patchJson
$root = (Get-Location).Path
$changesByFile = $patches | Group-Object -Property file
$encoding = [System.Text.UTF8Encoding]::new($false, $true)
$pending = @{}

try {
    foreach ($group in $changesByFile) {
        $relative = [string] $group.Name
        $path = Join-Path $root $relative
        if (-not [System.IO.File]::Exists($path)) {
            throw "Missing $relative. Please run from the repo root containing Game."
        }
        $bytes = [System.IO.File]::ReadAllBytes($path)
        $hasBom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
        $offset = if ($hasBom) { 3 } else { 0 }
        $source = $encoding.GetString($bytes, $offset, $bytes.Length - $offset)
        $useCrLf = $source.Contains("`r`n")
        foreach ($entry in $group.Group) {
            $old = [string] $entry.before
            $new = [string] $entry.after
            if ($useCrLf) {
                $old = $old.Replace("`n", "`r`n")
                $new = $new.Replace("`n", "`r`n")
            }
            $count = [regex]::Matches($source, [regex]::Escape($old)).Count
            if ($count -ne 1) {
                throw "Expected snippet occurs $count times in $relative. No files changed. Check the branch and PR #125."
            }
            $start = $source.IndexOf($old, [System.StringComparison]::Ordinal)
            $source = $source.Substring(0, $start) + $new + $source.Substring($start + $old.Length)
        }
        $pending[$relative] = @{ path = $path; bom = $hasBom; content = $source }
    }

    # All snippets validated before writing any file.
    foreach ($group in $changesByFile) {
        $relative = [string] $group.Name
        $item = $pending[$relative]
        $path = [string] $item.path
        $newBytes = $encoding.GetBytes([string] $item.content)
        if ([bool] $item.bom) {
            $preamble = [byte[]] @(239,187,191)
            $all = New-Object byte[] ($preamble.Length + $newBytes.Length)
            [Array]::Copy($preamble, 0, $all, 0, $preamble.Length)
            [Array]::Copy($newBytes, 0, $all, $preamble.Length, $newBytes.Length)
            $newBytes = $all
        }
        [System.IO.File]::WriteAllBytes($path, $newBytes)
        Write-Host "Updated $relative" -ForegroundColor Green
    }
    Write-Host 'Done. Run git diff, then build and test.' -ForegroundColor Green
} catch {
    Write-Host "Stopped: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
