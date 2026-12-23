param([ValidateRange(5,60)][int]$Seconds=20)
$ErrorActionPreference="Stop"
Add-Type -AssemblyName System.Windows.Forms
function Test-SarienPower {
    if([System.Windows.Forms.SystemInformation]::PowerStatus.PowerLineStatus -ne 'Online'){throw 'Connect AC power.'}
}
Test-SarienPower
$cpu=Get-CimInstance Win32_Processor
if($cpu.Name -notmatch 'i5-8265U' -or $cpu.NumberOfLogicalProcessors -ne 8 -or $cpu.MaxClockSpeed -ne 1800){throw 'Requires i5-8265U with the Sarien 1800 MHz counter reference.'}
if(!('SarienBench' -as [type])){
Add-Type -TypeDefinition @"
using System;
using System.Diagnostics;
using System.Threading;
public static class SarienBench {
    static volatile bool cancel;
    static Thread[] workers;
    static long end;
    static void Work(){
        double x=1.1;
        while(!cancel && Stopwatch.GetTimestamp()<end){
            for(int i=0;i<4096;i++) x=Math.Sqrt(x+2.12345);
        }
        GC.KeepAlive(x);
    }
    public static void Start(int count,int seconds){
        cancel=false;
        end=Stopwatch.GetTimestamp()+seconds*Stopwatch.Frequency;
        workers=new Thread[count];
        for(int i=0;i<count;i++){
            var t=new Thread(Work);
            t.IsBackground=true;
            t.Priority=ThreadPriority.BelowNormal;
            workers[i]=t;
            t.Start();
        }
    }
    public static void Stop(){
        cancel=true;
        if(workers!=null)foreach(var t in workers)if(t!=null && t.IsAlive)t.Join(1000);
    }
}
"@
}
$paths='% Processor Performance','% Processor Time','Performance Limit Flags'|ForEach-Object {"\Processor Information(_Total)\$_"}
Write-Host 'Estimated MHz from Windows counters. Flags are not a temperature reading. Ctrl+C stops the test.'
foreach($phase in @(@(0,2),@(1,5),@(8,$Seconds),@(0,4))){
    $n,$duration=$phase
    Test-SarienPower
    $samples=@()
    try{
        [SarienBench]::Start($n,($duration+3))
        Get-Counter -Counter $paths -MaxSamples $duration -SampleInterval 1|ForEach-Object {
            Test-SarienPower
            $v=$_.CounterSamples.CookedValue
            $mhz=[math]::Round($v[0]*18)
            $samples+=$mhz
            Write-Host ('{0} workers  {1,4} MHz  {2,3:N0}% busy  flags {3}' -f $n,$mhz,$v[1],$v[2])
        }
    } finally {[SarienBench]::Stop()}
    $m=$samples|Measure-Object -Average -Minimum -Maximum
    Write-Host ('{0} workers  mean {1:N0} MHz  range {2}-{3}' -f $n,$m.Average,$m.Minimum,$m.Maximum) -ForegroundColor Cyan
}
