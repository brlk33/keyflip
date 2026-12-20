$ErrorActionPreference = 'Stop'
$groups = @(
    (Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'),
    (Join-Path ${env:ProgramFiles(x86)} 'Microsoft\Edge\Application\msedge.exe')
)
$browser = $groups | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (!$browser) { throw 'Neither Chrome nor Edge is installed on the test runner' }
foreach ($mode in @('search','chat')) {
    $fixtureDir = Join-Path $env:RUNNER_TEMP ("keyflip-browser-"+$mode+"-"+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $fixtureDir | Out-Null
    $fixture = Join-Path $fixtureDir 'fixture.html'
    $html = @'
<!doctype html>
<meta charset="UTF-8">
<title>KeyFlip-CI-caret-__MODE__</title>
<style>input, div{margin:24px;padding:12px;width:75%;border:1px solid;font:24px sans-serif}</style>
__FIELD__
<script>
window.addEventListener('load',()=>{
  const el=document.getElementById('sample');
  let pasted=0,typed=0;
  let update=()=>{document.title='KeyFlip-CI-caret-__MODE__ paste='+pasted+':typed='+typed;};
  el.addEventListener('paste',()=>{++pasted;update();});
  el.addEventListener('beforeinput',e=>{if(e.inputType==='insertText'){++typed;update();}});
  el.focus();
  if(el.tagName==='INPUT'){
    el.value='prefix Z! tail';
    el.setSelectionRange(9,9);
  }else{
    el.textContent='prefix Z! tail';
    const r=document.createRange();
    r.setStart(el.firstChild,9);
    r.collapse(true);
    getSelection().removeAllRanges();
    getSelection().addRange(r);
  }
});
</script>
'@
    $field = if ($mode -eq 'search') { '<input autofocus type="search" id="sample" aria-label="KeyFlip CI input">' } else {
        '<div autofocus contenteditable="true" role="textbox" id="sample" aria-label="KeyFlip CI input"></div>'
    }
    $html.Replace('__MODE__',$mode).Replace('__FIELD__',$field) | Set-Content -LiteralPath $fixture -Encoding utf8
    $url = [System.Uri]::new($fixture).AbsoluteUri
    $profile = Join-Path $fixtureDir 'profile'
    $b = Start-Process -FilePath $browser -ArgumentList @("--user-data-dir=""$profile""",'--no-first-run','--no-default-browser-check','--enable-features=UiaProvider','--force-renderer-accessibility',"--app=$url") -PassThru
    try {
        Write-Host "Testing $mode in the runner browser"
        & .\out\browser-caret.exe $mode
        if ($LASTEXITCODE) { throw "Browser regression in $mode field (exit $LASTEXITCODE)" }
    } finally {
        $b.Refresh()
        if (!$b.HasExited) { [void]$b.CloseMainWindow() }
        Get-Process -Id $b.Id -ErrorAction SilentlyContinue | Stop-Process -ErrorAction SilentlyContinue
    }
}
