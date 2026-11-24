# Generate temporary voice assets for the Riverfront squad prototype.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech

$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $root 'Intermediate/RiverfrontSources/Audio'
New-Item -Path $source -ItemType Directory -Force | Out-Null
$lines = @(
    @{ Name = 'SW_SquadCall01'; Text = 'You still with me?'; Voice = 0; Rate = 2 },
    @{ Name = 'SW_SquadReply01'; Text = "Yeah, I'm here!"; Voice = 1; Rate = 3 },
    @{ Name = 'SW_SquadCall02'; Text = 'Everybody okay?'; Voice = 1; Rate = 3 },
    @{ Name = 'SW_SquadReply02'; Text = "I'm all right!"; Voice = 0; Rate = 2 },
    @{ Name = 'SW_SquadCall03'; Text = "I'm right here!"; Voice = 0; Rate = 3 },
    @{ Name = 'SW_SquadReply03'; Text = 'I hear you!'; Voice = 1; Rate = 2 },
    @{ Name = 'SW_SquadCall04'; Text = 'Hey. You okay back there?'; Voice = 1; Rate = 2 },
    @{ Name = 'SW_SquadReply04'; Text = "Yeah, yeah. I'm good."; Voice = 0; Rate = 4 },
    @{ Name = 'SW_SquadCall05'; Text = 'Hang on a second.'; Voice = 0; Rate = 3 },
    @{ Name = 'SW_SquadReply05'; Text = "Okay. I'm with you."; Voice = 1; Rate = 1 },
    @{ Name = 'SW_SquadCall06'; Text = 'Hey! You hear me?'; Voice = 1; Rate = 3 },
    @{ Name = 'SW_SquadReply06'; Text = 'Loud and clear.'; Voice = 0; Rate = 2 }
)

$reader = [System.Speech.Synthesis.SpeechSynthesizer]::new()
try {
    $voices = @($reader.GetInstalledVoices() | Where-Object {
        $_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq 'en'
    } | ForEach-Object { $_.VoiceInfo.Name })
    if (-not $voices.Count) { throw 'An English Windows speech voice is required.' }
    $cast = @(
        $(if ('Microsoft David Desktop' -in $voices) { 'Microsoft David Desktop' } else { $voices[0] })
        $(if ('Microsoft Mark' -in $voices) { 'Microsoft Mark' } else { $voices[-1] })
    )
    $format = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(48000, 'Sixteen', 'Mono')
    foreach ($line in $lines) {
        $path = Join-Path $source ($line.Name + '.wav')
        $reader.SelectVoice($cast[$line.Voice])
        $reader.Rate = $line.Rate
        $reader.SetOutputToWaveFile($path, $format)
        $reader.Speak($line.Text)
        $reader.SetOutputToNull()
    }
} finally {
    $reader.Dispose()
}
