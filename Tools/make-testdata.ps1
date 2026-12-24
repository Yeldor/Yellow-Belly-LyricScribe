# Regenerates the StressTest fixtures using Windows TTS.
# They only need to say distinguishable words - the test checks that the final
# transcript contains "bravo" and not "alpha".
$dir = Join-Path $PSScriptRoot "testdata"
New-Item -ItemType Directory -Force $dir | Out-Null
Add-Type -AssemblyName System.Speech
$fmt = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(
    44100, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,
    [System.Speech.AudioFormat.AudioChannel]::Mono)

foreach ($pair in @(
    @('alpha','The alpha file. Alpha alpha alpha. This is the first recording, alpha.'),
    @('bravo','The bravo file. Bravo bravo bravo. This is the second recording, bravo.'))) {
    $synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
    $path = Join-Path $dir "$($pair[0]).wav"
    $synth.SetOutputToWaveFile($path, $fmt)
    $synth.Speak($pair[1])
    $synth.Dispose()
    "wrote $path"
}
