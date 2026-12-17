# Runs a harness eval only in the client logged in as $Name (both clients share the command file):
# the body is guarded, and the command is resent until that client answers.
param([Parameter(Mandatory)][string]$Body, [string]$Name = 'Gnogiri', [int]$Tries = 12)
$sc = 'F:\Games\RavenCraft\Interface\AddOns\!TestHarness\tools\Send-Command.ps1'
$guarded = "if UnitName('player') ~= '$Name' then return '__skip__' end`n" + $Body
for ($i = 0; $i -lt $Tries; $i++) {
    $out = & $sc eval -Body $guarded 2>&1 | Out-String
    if ($out -notmatch '__skip__') { $out; return }
}
"no reply from $Name after $Tries tries"
