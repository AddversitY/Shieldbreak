$ErrorActionPreference='Stop'
$inv=[Globalization.CultureInfo]::InvariantCulture
$s=@(Get-Counter -Counter '\GPU Engine(*)\Utilization Percentage' -SampleInterval 1 -MaxSamples 1)
if($s.Count -ne 1){throw ('Get-Counter returned ' + $s.Count + ' sample sets')}
$r=@(foreach($c in $s[0].CounterSamples){[pscustomobject]@{path=($c.Path -replace '^\\\\[^\\]*','');instance=$c.InstanceName;value=$c.CookedValue.ToString('R',$inv);status=[int64]$c.Status}})
[pscustomobject]@{schema='sb-gpu-sample/1';timestamp_utc=$s[0].Timestamp.ToUniversalTime().ToString('o');collected_utc=[DateTime]::UtcNow.ToString('o');count=$r.Count;readings=$r}|ConvertTo-Json -Depth 3 -Compress
