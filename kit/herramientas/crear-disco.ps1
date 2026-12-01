<#
  DreamSwan - makes a ready-to-play Dreamcast disc (CDI for a CD-R, GDI for GDEMU / emulators) from the WonderSwan /
  WonderSwan Color games you drag onto it. / Crea un disco de Dreamcast listo para jugar (CDI para CD-R, GDI para
  GDEMU / emuladores) con los juegos de WonderSwan / WonderSwan Color que le arrastres.

  Usage / Uso: drag files (.ws / .wsc), folders or compressed files (.zip .7z .rar ...) onto CREAR-DISCO.bat
               arrastra ficheros (.ws / .wsc), carpetas o archivos comprimidos (.zip .7z .rar ...) sobre CREAR-DISCO.bat
               (or / o: crear-disco.ps1 <path> [...])

  Result / Resultado: folder "<name> - Dreamcast" next to the first item, with the .cdi and the GDI\ folder.
  One game -> the disc boots it directly; several -> the DreamSwan file browser.
  Folders / compressed files: by default one good copy of each game is kept (no bad dumps, trainers, hacks,
  duplicates) plus the best fan translation of each game. CREAR-DISCO-TODO.bat keeps everything.
  Too big for a CD-R (about 670 MB)? It makes several discs automatically.
  Compressed files are opened with the tar.exe that comes with Windows 10/11 (zip, 7z, rar...); if that fails, with
  7-Zip or WinRAR when they are installed. Nothing else is needed: herramientas\cdi4dc.exe (img4dc) is included.
#>
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Entradas)
$ErrorActionPreference = "Stop"
$kit = Split-Path -Parent $PSScriptRoot
$dc = Join-Path $kit "dreamcast"
$cdi4dc = Join-Path $PSScriptRoot "cdi4dc.exe"
$todo = ($env:DREAMSWAN_TODO -eq "1")
$es = ((Get-UICulture).TwoLetterISOLanguageName -eq "es")
function T([string]$en, [string]$esp) { if ($es) { return $esp } else { return $en } }

if (-not $Entradas -or $Entradas.Count -eq 0) {
    Write-Host (T "Drag your WonderSwan ROMs (.ws / .wsc), a folder or an archive (.zip .7z .rar) onto CREAR-DISCO.bat" "Arrastra tus ROMs de WonderSwan (.ws / .wsc), una carpeta o un archivo comprimido (.zip .7z .rar) sobre CREAR-DISCO.bat")
    exit 1
}

# Known dumps (SHA1): bad dumps are flagged. Names as in GoodWSx / No-Intro. / Volcados conocidos (SHA1).
$conocidas = @{
    "5EAEAB859E5F647FAC354DAD285A311387EA126B" = @("Makaimura (J) [M]", "OK")
    "ED89041694A1C3B036FB386BAE40BC88C5313C0B" = @("Makaimura (J) [M][b1]", "MALA")
    "522FCC3336E21304E2C47292E57B558C129C4998" = @("Makaimura (J) [M][b2]", "MALA")
    "5B7481757F7F9627A260926C3E8FFC4A335AA980" = @("Makaimura (J) [M][b3]", "MALA")
    "0B867D04E24EB6948707D474F5D2FBC38D3F0DA9" = @("Makaimura (J) [M][t1]", "TRAINER")
    "ACEDC5B2802D5BF778249ABB5697647F2977A426" = @("Makaimura (J) [M][t2]", "TRAINER")
    "A8F8D3EFC9B2D5741081E05F517D746EE5437F87" = @("Riviera - Yakusoku no Chi Riviera (J)", "OK")
}

# --- sources: files, folders, archives (nested up to 3 levels). -LiteralPath: names have [ ] (GoodTools) ---
$temp = Join-Path ([IO.Path]::GetTempPath()) ("DreamSwan-" + [guid]::NewGuid().ToString("N").Substring(0, 8))
$reRom = '\.(ws|wsc)$'
$reArch = '\.(zip|7z|rar|tar|gz|tgz|bz2|xz)$'
$roms = New-Object System.Collections.Generic.List[object]       # @{Path; Name; Set}  Set = came from a folder or archive

function Extraer([string]$arch) {
    $dest = Join-Path $temp ([guid]::NewGuid().ToString("N").Substring(0, 8))
    [void][IO.Directory]::CreateDirectory($dest)
    Write-Host ("  " + (T "Opening" "Abriendo") + ": " + (Split-Path $arch -Leaf))
    # only the game files and nested compressed files are extracted (an archive can be hundreds of MB)
    $pat = '*.ws', '*.WS', '*.wsc', '*.WSC', '*.zip', '*.ZIP', '*.7z', '*.7Z', '*.rar', '*.RAR'
    $inc = @(); foreach ($p in $pat) { $inc += '--include'; $inc += $p }
    $ea = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    $ok = $false
    try {
        # tar complains (and returns an error) about every pattern that matches nothing: only "did anything come out?" counts
        & (Join-Path $env:SystemRoot "System32\tar.exe") -xf $arch -C $dest @inc 2>$null
        $ok = ($null -ne (Get-ChildItem -LiteralPath $dest -Recurse -File -ErrorAction SilentlyContinue | Select-Object -First 1))
        if (-not $ok) {                                     # fallback: 7-Zip or WinRAR, only if the user already has them installed
            $pf = @($env:ProgramFiles, ${env:ProgramFiles(x86)}) | Where-Object { $_ }
            $z = $pf | ForEach-Object { Join-Path $_ "7-Zip\7z.exe" } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
            $w = $pf | ForEach-Object { Join-Path $_ "WinRAR\WinRAR.exe" } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
            if ($z) { & $z x -y -bso0 -bsp0 "-o$dest" -- $arch '*.ws' '*.wsc' '*.zip' '*.7z' '*.rar' -r }
            elseif ($w) { & $w x -y -ibck -- $arch '*.ws' '*.wsc' "$dest\" }
            $ok = ($null -ne (Get-ChildItem -LiteralPath $dest -Recurse -File -ErrorAction SilentlyContinue | Select-Object -First 1))
        }
    } finally { $ErrorActionPreference = $ea }
    if (-not $ok) { Write-Warning ((T "Could not open (extract it by hand and drag the folder)" "No se pudo abrir (extraelo a mano y arrastra la carpeta)") + ": $arch") }
    return $dest
}

function Buscar([string]$ruta, [int]$prof, [bool]$conjunto) {
    if (Test-Path -LiteralPath $ruta -PathType Container) {
        foreach ($f in Get-ChildItem -LiteralPath $ruta -File -Recurse) {
            if ($f.Name -match $reRom) { $roms.Add([pscustomobject]@{ Path = $f.FullName; Name = $f.Name; Set = $true }) }
            elseif ($f.Name -match $reArch -and $prof -lt 3) { Buscar $f.FullName ($prof + 1) $true }
        }
    } elseif (Test-Path -LiteralPath $ruta -PathType Leaf) {
        $nm = Split-Path $ruta -Leaf
        if ($nm -match $reRom) { $roms.Add([pscustomobject]@{ Path = (Get-Item -LiteralPath $ruta).FullName; Name = $nm; Set = $conjunto }) }
        elseif ($nm -match $reArch -and $prof -lt 3) { Buscar (Extraer (Get-Item -LiteralPath $ruta).FullName) ($prof + 1) $true }
        else { Write-Warning ((T "Not a WonderSwan ROM or archive (.ws .wsc .zip .7z .rar)" "No es una ROM de WonderSwan ni un archivo comprimido (.ws .wsc .zip .7z .rar)") + ": $ruta") }
    } else { Write-Warning ((T "Does not exist" "No existe") + ": $ruta") }
}

# --- romset filter: one good copy of each game + best fan translation (same rules as the DreamSwan test discs) ---
function Version([string]$n) {
    if ($n -match '\(V(\d+)\.(\d+)\)') { return [int]$Matches[1] * 1000 + [int]$Matches[2] }
    if ($n -match '\(Rev (\d+)\)') { return [int]$Matches[1] * 1000 }
    return 0
}
function Region([string]$n) {
    if ($n -match '\((As|Asia)\b') { return 1 }
    if ($n -match '\((J|Japan)\b|\(World') { return 3 }
    return 2
}
function Filtrar($items) {
    $mejor = @{}; $trad = @{}; $fuera = 0
    foreach ($it in $items) {
        $n = $it.Name
        $low = $n.ToLowerInvariant()
        $ext = [IO.Path]::GetExtension($low)
        $base = ([IO.Path]::GetFileNameWithoutExtension($n) -replace '\s*[\(\[].*$', '').ToLowerInvariant()
        $malo = ($low -match '\[(b|f|o|t|a|h)\d*\]') -or ($low -match '\(hack\)|\(pd\)|taikenban|\((beta|proto|demo|sample)')
        if ($n -match '\[T([+-])([A-Za-z]+)([0-9.]*)[^\]]*\]') {
            if ($malo) { $fuera++; continue }
            $full = if ($Matches[1] -eq '+') { 1 } else { 0 }
            $lang = $Matches[2].ToLowerInvariant().Substring(0, [Math]::Min(3, $Matches[2].Length))
            $ver = 0.0; [void][double]::TryParse($Matches[3].Trim('.'), [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$ver)
            $sc = $full * 100000 + $ver
            $k = "$base|$lang|$ext"
            if (-not $trad.ContainsKey($k)) { $trad[$k] = @($sc, $it) }
            elseif ($sc -gt $trad[$k][0]) { $trad[$k] = @($sc, $it); $fuera++ } else { $fuera++ }
            continue
        }
        if ($malo) { $fuera++; continue }
        $reg = Region $n
        $sc = $reg * 1000000 + (Version $n) * 10 + $(if ($n.Contains('[!]')) { 1 } else { 0 })
        $k = "$base|$ext"
        if (-not $mejor.ContainsKey($k)) { $mejor[$k] = @($sc, $it, $reg, $base) }
        elseif ($sc -gt $mejor[$k][0]) { $mejor[$k] = @($sc, $it, $reg, $base); $fuera++ } else { $fuera++ }
    }
    $conJ = @{}
    foreach ($v in $mejor.Values) { if ($v[2] -ne 1) { $conJ[$v[3]] = $true } }
    $sel = New-Object System.Collections.Generic.List[object]
    foreach ($v in $mejor.Values) {
        if ($v[2] -eq 1 -and $conJ.ContainsKey($v[3])) { $fuera++; continue }      # Asian release only when there is no Japanese one
        $sel.Add($v[1])
    }
    foreach ($v in $trad.Values) { $sel.Add($v[1]) }
    return @{ Sel = $sel; Fuera = $fuera }
}

# --- generador ISO9660 (C#), el mismo que el kit de BennuGD2 para Dreamcast ---
Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Text;
using System.Collections.Generic;

public class WsIsoDir  { public string Name; public WsIsoDir Parent; public List<WsIsoDir> Dirs = new List<WsIsoDir>(); public List<WsIsoFile> Files = new List<WsIsoFile>(); public int Lba, Sectors, Number; }
public class WsIsoFile { public string Name, Src; public long Size; public int Lba; }

public static class WsIso {
    const int S = 2048;
    static int Base;
    static void B32(byte[] b, int o, uint v) {
        b[o] = (byte)v; b[o+1] = (byte)(v >> 8); b[o+2] = (byte)(v >> 16); b[o+3] = (byte)(v >> 24);
        b[o+4] = (byte)(v >> 24); b[o+5] = (byte)(v >> 16); b[o+6] = (byte)(v >> 8); b[o+7] = (byte)v;
    }
    static void B16(byte[] b, int o, ushort v) { b[o] = (byte)v; b[o+1] = (byte)(v >> 8); b[o+2] = (byte)(v >> 8); b[o+3] = (byte)v; }
    static void Txt(byte[] b, int o, int n, string s) { for (int i = 0; i < n; i++) b[o+i] = (byte)(i < s.Length ? s[i] : ' '); }
    /* Nombres reales de los ficheros (nombre ISO en mayusculas -> nombre original). Se guardan con Rock Ridge (entrada NM),
       que la Dreamcast (KallistiOS) lee: nombres largos, con minusculas, espacios, acentos y simbolos. El nombre ISO corto
       sigue ahi como respaldo. */
    public static Dictionary<string, string> Rr = new Dictionary<string, string>();
    static byte[] Nm(string real, int nameLen) {
        int head = 33 + nameLen; if ((head & 1) == 1) head++;
        int max = 254 - head - 5; if (max > 250) max = 250;          /* el registro entero cabe en 255 bytes */
        byte[] b = Encoding.UTF8.GetBytes(real);
        if (b.Length > max) {
            string ext = Path.GetExtension(real);
            string stem = real.Substring(0, real.Length - ext.Length);
            while (stem.Length > 1 && Encoding.UTF8.GetByteCount(stem + ext) > max) stem = stem.Substring(0, stem.Length - 1);
            b = Encoding.UTF8.GetBytes(stem + ext);
        }
        byte[] e = new byte[5 + b.Length];
        e[0] = (byte)'N'; e[1] = (byte)'M'; e[2] = (byte)e.Length; e[3] = 1; e[4] = 0;
        Array.Copy(b, 0, e, 5, b.Length);
        return e;
    }
    static byte[] Rec(byte[] name, int lba, uint size, bool dir) { return Rec(name, lba, size, dir, null); }
    static byte[] Rec(byte[] name, int lba, uint size, bool dir, byte[] su) {
        int len = 33 + name.Length; if ((len & 1) == 1) len++;
        int total = len + (su == null ? 0 : su.Length); if ((total & 1) == 1) total++;
        byte[] r = new byte[total];
        if (su != null) Array.Copy(su, 0, r, len, su.Length);
        r[0] = (byte)total;
        B32(r, 2, (uint)lba); B32(r, 10, size);
        DateTime d = DateTime.Now;
        r[18] = (byte)(d.Year - 1900); r[19] = (byte)d.Month; r[20] = (byte)d.Day; r[21] = (byte)d.Hour; r[22] = (byte)d.Minute; r[23] = (byte)d.Second;
        r[25] = (byte)(dir ? 2 : 0);
        B16(r, 28, 1);
        r[32] = (byte)name.Length;
        Array.Copy(name, 0, r, 33, name.Length);
        return r;
    }
    static byte[] N(string s) { return Encoding.ASCII.GetBytes(s); }
    static List<byte[]> DirRecs(WsIsoDir d) {
        var l = new List<byte[]>();
        byte[] sp = d.Parent == null ? new byte[] { (byte)'S', (byte)'P', 7, 1, 0xBE, 0xEF, 0 } : null;   /* SUSP: marca Rock Ridge en la raiz */
        l.Add(Rec(new byte[] { 0 }, Base + d.Lba, (uint)(d.Sectors * S), true, sp));
        WsIsoDir p = d.Parent ?? d;
        l.Add(Rec(new byte[] { 1 }, Base + p.Lba, (uint)(p.Sectors * S), true));
        foreach (var c in d.Dirs) l.Add(Rec(N(c.Name), Base + c.Lba, (uint)(c.Sectors * S), true));
        foreach (var f in d.Files) {
            byte[] n = N(f.Name + ";1");
            string real;
            l.Add(Rec(n, Base + f.Lba, (uint)f.Size, false, Rr.TryGetValue(f.Name, out real) ? Nm(real, n.Length) : null));
        }
        return l;
    }
    static int SectorsFor(List<byte[]> recs) {
        int sec = 1, used = 0;
        foreach (var r in recs) { if (used + r.Length > S) { sec++; used = 0; } used += r.Length; }
        return sec;
    }
    /* files: ruta dentro del disco ("DIR/FICH.EXT") -> fichero local. baseLba: 45000 (GD-ROM) o 11702 (CD-R) */
    public static void Build(Dictionary<string, string> files, string ipbin, string outIso, int baseLba, string volid) {
        Base = baseLba;
        var root = new WsIsoDir { Name = "" };
        foreach (var kv in files) {
            string[] parts = kv.Key.ToUpperInvariant().Split('/');
            WsIsoDir dd = root;
            for (int i = 0; i < parts.Length - 1; i++) {
                string pn = parts[i];
                WsIsoDir nx = dd.Dirs.Find(x => x.Name == pn);
                if (nx == null) { nx = new WsIsoDir { Name = pn, Parent = dd }; dd.Dirs.Add(nx); }
                dd = nx;
            }
            dd.Files.Add(new WsIsoFile { Name = parts[parts.Length - 1], Src = kv.Value, Size = new FileInfo(kv.Value).Length });
        }
        var all = new List<WsIsoDir>(); all.Add(root);
        for (int i = 0; i < all.Count; i++) {
            all[i].Dirs.Sort((a, b) => string.CompareOrdinal(a.Name, b.Name));
            all[i].Files.Sort((a, b) => string.CompareOrdinal(a.Name, b.Name));
            all.AddRange(all[i].Dirs);
        }
        for (int i = 0; i < all.Count; i++) all[i].Number = i + 1;
        int ptSize = 0;
        foreach (var d in all) { int n = d == root ? 1 : d.Name.Length; ptSize += 8 + n + (n & 1); }
        int ptSec = (ptSize + S - 1) / S;
        int cur = 18;
        int ptL = cur; cur += ptSec;
        int ptM = cur; cur += ptSec;
        foreach (var d in all) { d.Sectors = 1; }
        foreach (var d in all) d.Sectors = SectorsFor(DirRecs(d));
        foreach (var d in all) { d.Lba = cur; cur += d.Sectors; }
        var allFiles = new List<WsIsoFile>();
        foreach (var d in all) allFiles.AddRange(d.Files);
        foreach (var f in allFiles) { f.Lba = cur; cur += (int)((f.Size + S - 1) / S); }
        int total = cur;
        using (var fs = new FileStream(outIso, FileMode.Create, FileAccess.Write)) {
            byte[] sys = new byte[16 * S];
            byte[] ip = File.ReadAllBytes(ipbin);
            Array.Copy(ip, sys, Math.Min(ip.Length, sys.Length));
            fs.Write(sys, 0, sys.Length);
            byte[] pvd = new byte[S];
            pvd[0] = 1; Txt(pvd, 1, 5, "CD001"); pvd[6] = 1;
            Txt(pvd, 8, 32, "SEGA SEGAKATANA"); Txt(pvd, 40, 32, volid);
            B32(pvd, 80, (uint)(Base + total));
            B16(pvd, 120, 1); B16(pvd, 124, 1); B16(pvd, 128, S);
            B32(pvd, 132, (uint)ptSize);
            pvd[140] = (byte)(Base + ptL); pvd[141] = (byte)((Base + ptL) >> 8); pvd[142] = (byte)((Base + ptL) >> 16); pvd[143] = (byte)((Base + ptL) >> 24);
            uint m = (uint)(Base + ptM); pvd[148] = (byte)(m >> 24); pvd[149] = (byte)(m >> 16); pvd[150] = (byte)(m >> 8); pvd[151] = (byte)m;
            byte[] rr = Rec(new byte[] { 0 }, Base + root.Lba, (uint)(root.Sectors * S), true);
            Array.Copy(rr, 0, pvd, 156, 34);
            Txt(pvd, 190, 128, ""); Txt(pvd, 318, 128, ""); Txt(pvd, 446, 128, ""); Txt(pvd, 574, 128, "WSDC WONDERSWAN DREAMCAST");
            Txt(pvd, 702, 37, ""); Txt(pvd, 739, 37, ""); Txt(pvd, 776, 37, "");
            string fecha = DateTime.Now.ToString("yyyyMMddHHmmss") + "00";
            Txt(pvd, 813, 16, fecha); Txt(pvd, 830, 16, fecha); Txt(pvd, 847, 16, "0000000000000000"); Txt(pvd, 864, 16, "0000000000000000");
            pvd[881] = 1;
            fs.Write(pvd, 0, S);
            byte[] term = new byte[S]; term[0] = 255; Txt(term, 1, 5, "CD001"); term[6] = 1;
            fs.Write(term, 0, S);
            for (int t = 0; t < 2; t++) {
                byte[] pt = new byte[ptSec * S]; int o = 0;
                foreach (var d in all) {
                    byte[] n = d == root ? new byte[] { 0 } : N(d.Name);
                    pt[o] = (byte)n.Length;
                    uint l = (uint)(Base + d.Lba); ushort par = (ushort)(d.Parent == null ? 1 : d.Parent.Number);
                    if (t == 0) { pt[o+2] = (byte)l; pt[o+3] = (byte)(l >> 8); pt[o+4] = (byte)(l >> 16); pt[o+5] = (byte)(l >> 24); pt[o+6] = (byte)par; pt[o+7] = (byte)(par >> 8); }
                    else { pt[o+2] = (byte)(l >> 24); pt[o+3] = (byte)(l >> 16); pt[o+4] = (byte)(l >> 8); pt[o+5] = (byte)l; pt[o+6] = (byte)(par >> 8); pt[o+7] = (byte)par; }
                    Array.Copy(n, 0, pt, o + 8, n.Length);
                    o += 8 + n.Length + (n.Length & 1);
                }
                fs.Write(pt, 0, pt.Length);
            }
            foreach (var d in all) {
                byte[] blk = new byte[d.Sectors * S]; int sec = 0, used = 0;
                foreach (var r in DirRecs(d)) {
                    if (used + r.Length > S) { sec++; used = 0; }
                    Array.Copy(r, 0, blk, sec * S + used, r.Length); used += r.Length;
                }
                fs.Write(blk, 0, blk.Length);
            }
            foreach (var f in allFiles) {
                byte[] data = File.ReadAllBytes(f.Src);
                fs.Write(data, 0, data.Length);
                int pad = (int)((S - data.Length % S) % S);
                if (pad > 0) fs.Write(new byte[pad], 0, pad);
            }
        }
    }
}
"@

# --- IP.BIN with the title ("software name" field: 128 bytes at 0x80) ---
function IpConTitulo([string]$origen, [string]$destino, [string]$titulo) {
    $ip = [IO.File]::ReadAllBytes($origen)
    $t = (($titulo.ToUpper() -replace '[^ -~]', '?') + (" " * 128)).Substring(0, 128)
    for ($i = 0; $i -lt 128; $i++) { $ip[0x80 + $i] = [byte][char]$t[$i] }
    [IO.File]::WriteAllBytes($destino, $ip)
}

# --- short names inside the disc (plain ISO9660: upper case, 30 characters max); the real name goes in Rock Ridge ---
function NombreIso([string]$f, $usados) {
    $b = [IO.Path]::GetFileNameWithoutExtension($f)
    $e = [IO.Path]::GetExtension($f).ToUpper()
    $b = ($b -replace '\s*[\(\[].*$', '')
    $b = ($b.ToUpper() -replace '[^A-Z0-9]+', '_').Trim('_')
    if (-not $b) { $b = "GAME" }
    $max = 30 - $e.Length
    if ($b.Length -gt $max) { $b = $b.Substring(0, $max).Trim('_') }
    $nom = $b + $e; $i = 2
    while ($usados.Contains($nom)) { $s = "_$i"; $nom = $b.Substring(0, [Math]::Min($b.Length, $max - $s.Length)) + $s + $e; $i++ }
    [void]$usados.Add($nom)
    return $nom
}

function Ficheros($grupo, [string]$primero) {
    $d = New-Object 'System.Collections.Generic.Dictionary[string,string]'
    $usados = New-Object 'System.Collections.Generic.HashSet[string]'
    [void]$usados.Add("1ST_READ.BIN")
    [WsIso]::Rr.Clear()
    foreach ($it in $grupo) {
        $iso = NombreIso $it.Name $usados
        $d[$iso] = $it.Path
        [WsIso]::Rr[$iso.ToUpperInvariant()] = $it.Name        # real name (Rock Ridge): long, spaces, accents, symbols
    }
    $d["1ST_READ.BIN"] = $primero
    return , $d                          # the comma stops PowerShell from turning it into a list of pairs
}

# CD-R: about 670 MB of data per disc; GD-ROM / GDEMU: about 950 MB
function Agrupar($items, [long]$limite) {
    $grupos = New-Object System.Collections.Generic.List[object]
    $cur = New-Object System.Collections.Generic.List[object]; $uso = [long]2MB
    foreach ($it in ($items | Sort-Object { $_.Name })) {
        $sz = [long]([math]::Ceiling($it.Size / 2048.0) * 2048) + 2048
        if ($cur.Count -gt 0 -and ($uso + $sz) -gt $limite) { $grupos.Add($cur); $cur = New-Object System.Collections.Generic.List[object]; $uso = [long]2MB }
        $cur.Add($it); $uso += $sz
    }
    if ($cur.Count -gt 0) { $grupos.Add($cur) }
    return , $grupos
}

function HacerCdi($grupo, [string]$cdi, [string]$titulo, [string]$vol) {
    $w = Join-Path $temp "w"; [void][IO.Directory]::CreateDirectory($w)
    $ipc = Join-Path $w "IP_CDI.BIN"; IpConTitulo (Join-Path $dc "IP_CDI.BIN") $ipc $titulo
    $iso = Join-Path $w "datos.iso"
    [WsIso]::Build((Ficheros $grupo (Join-Path $dc "1ST_READ_CDI.BIN")), $ipc, $iso, 11702, $vol)
    $ea = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    try { $log = & $cdi4dc $iso $cdi 2>&1 } finally { $ErrorActionPreference = $ea }
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $cdi)) { $log | Out-String | Write-Host; throw "cdi4dc failed" }
    Remove-Item -LiteralPath $w -Recurse -Force -ErrorAction SilentlyContinue
}

function HacerGdi($grupo, [string]$dir, [string]$titulo, [string]$vol) {
    [void][IO.Directory]::CreateDirectory($dir)
    $w = Join-Path $temp "w"; [void][IO.Directory]::CreateDirectory($w)
    $ipg = Join-Path $w "IP_GDI.BIN"; IpConTitulo (Join-Path $dc "IP_GDI.BIN") $ipg $titulo
    [WsIso]::Build((Ficheros $grupo (Join-Path $dc "1ST_READ.BIN")), $ipg, (Join-Path $dir "track03.iso"), 45000, $vol)
    Copy-Item -LiteralPath (Join-Path $dc "track01.iso") -Destination $dir -Force
    Copy-Item -LiteralPath (Join-Path $dc "track02.raw") -Destination $dir -Force
    Set-Content -LiteralPath (Join-Path $dir "disc.gdi") -Encoding ASCII -Value @(
        "3",
        "1 0 4 2048 track01.iso 0",
        "2 450 0 2352 track02.raw 0",
        "3 45000 4 2048 track03.iso 0"
    )
    Remove-Item -LiteralPath $w -Recurse -Force -ErrorAction SilentlyContinue
}

# =============================== main ===============================
try {
    [void][IO.Directory]::CreateDirectory($temp)
    Write-Host (T "Looking for games..." "Buscando juegos...")
    foreach ($e in $Entradas) { Buscar $e 0 $false }
    if ($roms.Count -eq 0) { Write-Host (T "No WonderSwan games (.ws / .wsc) found." "No se ha encontrado ningun juego de WonderSwan (.ws / .wsc)."); exit 1 }
    $primerItem = (Get-Item -LiteralPath $Entradas[0]).FullName
    $origen = Split-Path -Parent $primerItem

    # one good copy of each game when a folder or compressed file was dragged (CREAR-DISCO-TODO.bat: everything)
    $sueltas = @($roms | Where-Object { -not $_.Set })
    $conj = @($roms | Where-Object { $_.Set })
    $lista = New-Object System.Collections.Generic.List[object]
    foreach ($x in $sueltas) { $lista.Add($x) }
    $fuera = 0
    if ($conj.Count -gt 0) {
        if ($todo) { foreach ($x in $conj) { $lista.Add($x) } }
        else { $r = Filtrar $conj; foreach ($x in $r.Sel) { $lista.Add($x) }; $fuera = $r.Fuera }
    }
    Write-Host ((T "Games found" "Juegos encontrados") + ": $($roms.Count)" + $(if ($fuera -gt 0) { "  -  " + (T "left out (bad dumps, hacks, duplicates)" "descartados (volcados malos, hacks, repetidos)") + ": $fuera" } else { "" }))

    # check each one (SHA1: known bad dumps, identical copies)
    Write-Host ""
    Write-Host (T "Checking..." "Comprobando...")
    $vistos = @{}; $final = New-Object System.Collections.Generic.List[object]; $dup = 0; $desc = 0; $conocida = 0
    foreach ($it in ($lista | Sort-Object { $_.Name })) {
        $fi = Get-Item -LiteralPath $it.Path
        $sha = (Get-FileHash -LiteralPath $it.Path -Algorithm SHA1).Hash
        if ($vistos.ContainsKey($sha)) { $dup++; continue }
        $vistos[$sha] = 1
        $c = $conocidas[$sha]
        if ($c) {
            $conocida++
            if ($c[1] -eq "MALA" -and $it.Set) { Write-Host ("  [!!] " + $it.Name + "  -> " + (T "bad dump, left out" "volcado defectuoso, descartado")) -ForegroundColor Red; continue }
            if ($c[1] -eq "MALA") { Write-Host ("  [!!] " + $it.Name + "  -> " + (T "BAD DUMP (" "VOLCADO DEFECTUOSO (") + $c[0] + (T "): use the good version" "): usa la version buena")) -ForegroundColor Red }
            if ($c[1] -eq "TRAINER") { Write-Host ("  [!]  " + $it.Name + "  -> " + (T "version with trainer (" "version con trainer (") + $c[0] + ")") -ForegroundColor Yellow }
        }
        if ($fi.Length -gt 8MB) {
            Write-Host ("  [i]  " + $it.Name + "  -> " + (T "big game (" "juego grande (") + [math]::Round($fi.Length / 1MB) + (T " MB): read from the disc in parts, may run a bit tight" " MB): se lee del disco por partes, puede ir algo justo")) -ForegroundColor Yellow
        }
        $it | Add-Member -NotePropertyName Size -NotePropertyValue $fi.Length -Force
        $final.Add($it)
    }
    if ($dup -gt 0) { Write-Host ("  " + (T "Identical copies skipped" "Copias identicas omitidas") + ": $dup") }
    if ($final.Count -eq 0) { Write-Host (T "Nothing left to put on a disc." "No queda nada que meter en el disco."); exit 1 }

    $unica = ($final.Count -eq 1)
    if ($unica) {
        $nombre0 = [IO.Path]::GetFileNameWithoutExtension($final[0].Name)
        $titulo = ($nombre0 -replace '\s*[\(\[].*$', '')
        $base = if ($nombre0.Length -gt 60) { $nombre0.Substring(0, 60).TrimEnd() } else { $nombre0 }   # short paths: cdi4dc.exe does not accept more than 260
    } else { $base = "DreamSwan"; $titulo = "DREAMSWAN" }
    $base = ($base -replace '[\\/:*?"<>|]', '_')
    $out = Join-Path $origen "$base - Dreamcast"
    [void][IO.Directory]::CreateDirectory($out)
    ($final | ForEach-Object { $_.Name }) | Set-Content -LiteralPath (Join-Path $out "games.txt") -Encoding UTF8

    $gCdi = Agrupar $final (670MB)
    $gGdi = Agrupar $final (950MB)
    $vol0 = ($titulo.ToUpper() -replace '[^A-Z0-9_]', '_'); if ($vol0.Length -gt 28) { $vol0 = $vol0.Substring(0, 28) }

    Write-Host ""
    Write-Host (T "Creating CDI (CD-R)..." "Creando CDI (CD-R)...")
    $cdis = @()
    for ($i = 0; $i -lt $gCdi.Count; $i++) {
        $n = $gCdi.Count
        $arch = if ($n -eq 1) { "$base.cdi" } else { "$base - " + (T "disc" "disco") + " $($i + 1) " + (T "of" "de") + " $n.cdi" }
        $cdi = Join-Path $out $arch
        $tit = if ($n -eq 1) { $titulo } else { "$titulo $($i + 1)/$n" }
        $v = if ($n -eq 1) { $vol0 } else { "${vol0}_$($i + 1)" }
        Write-Host ("  " + $arch + "  (" + $gCdi[$i].Count + " " + (T "games" "juegos") + ")")
        HacerCdi $gCdi[$i] $cdi $tit $v
        $cdis += $cdi
    }

    Write-Host (T "Creating GDI (GDEMU / emulators)..." "Creando GDI (GDEMU / emuladores)...")
    $gdis = @()
    for ($i = 0; $i -lt $gGdi.Count; $i++) {
        $n = $gGdi.Count
        $dir = if ($n -eq 1) { Join-Path $out "GDI" } else { Join-Path $out "GDI $($i + 1)" }
        $tit = if ($n -eq 1) { $titulo } else { "$titulo $($i + 1)/$n" }
        $v = if ($n -eq 1) { $vol0 } else { "${vol0}_$($i + 1)" }
        Write-Host ("  " + (Split-Path $dir -Leaf) + "  (" + $gGdi[$i].Count + " " + (T "games" "juegos") + ")")
        HacerGdi $gGdi[$i] $dir $tit $v
        $gdis += $dir
    }

    Write-Host ""
    Write-Host ((T "Ready" "Listo") + " ($($final.Count) " + (T "games" "juegos") + "):") -ForegroundColor Green
    foreach ($c in $cdis) { Write-Host ("  CD-R: " + $c + " (" + [math]::Round((Get-Item -LiteralPath $c).Length / 1MB, 1) + " MB)") }
    Write-Host ("        " + (T "-> burn each one to a CD-R with ImgBurn, Alcohol 120% or DiscJuggler" "-> graba cada uno en un CD-R con ImgBurn, Alcohol 120% o DiscJuggler"))
    foreach ($g in $gdis) { Write-Host ("  GDI : " + (Join-Path $g "disc.gdi")) }
    Write-Host ("        " + (T "-> copy the GDI folder to your GDEMU or open disc.gdi in Flycast" "-> copia la carpeta GDI a tu GDEMU o abre disc.gdi en Flycast"))
} finally {
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
