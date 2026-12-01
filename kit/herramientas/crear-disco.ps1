<#
  wsdc - crea un disco de Dreamcast con tus ROMs de WonderSwan / WonderSwan Color.
  Uso: arrastra una o varias ROMs (.ws / .wsc) o una carpeta sobre CREAR-DISCO.bat
       (o: crear-disco.ps1 <rom o carpeta> [...])

  Crea, junto a la ROM, la carpeta "<nombre> - Dreamcast" con:
    <nombre>.cdi   para grabar en un CD-R y jugar en una Dreamcast real (o en emuladores)
    GDI\disc.gdi   para GDEMU / Flycast
  Con una sola ROM el disco arranca directamente el juego; con varias sale el explorador.
  Comprueba el SHA1 de cada ROM contra las versiones probadas.
  Sin programas externos salvo herramientas\cdi4dc.exe (img4dc, GPLv3).
#>
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Roms)
$ErrorActionPreference = "Stop"
$kit = Split-Path -Parent $PSScriptRoot
$dc = Join-Path $kit "dreamcast"
$cdi4dc = Join-Path $PSScriptRoot "cdi4dc.exe"

if (-not $Roms -or $Roms.Count -eq 0) {
    Write-Host "Arrastra una ROM de WonderSwan (.ws o .wsc), varias, o una carpeta sobre CREAR-DISCO.bat"
    exit 1
}

# Versiones probadas (SHA1). Nombres de GoodWSx / No-Intro.
$conocidas = @{
    "5EAEAB859E5F647FAC354DAD285A311387EA126B" = @("Makaimura (J) [M]", "OK")
    "ED89041694A1C3B036FB386BAE40BC88C5313C0B" = @("Makaimura (J) [M][b1]", "MALA")
    "522FCC3336E21304E2C47292E57B558C129C4998" = @("Makaimura (J) [M][b2]", "MALA")
    "5B7481757F7F9627A260926C3E8FFC4A335AA980" = @("Makaimura (J) [M][b3]", "MALA")
    "0B867D04E24EB6948707D474F5D2FBC38D3F0DA9" = @("Makaimura (J) [M][t1]", "TRAINER")
    "ACEDC5B2802D5BF778249ABB5697647F2977A426" = @("Makaimura (J) [M][t2]", "TRAINER")
    "A8F8D3EFC9B2D5741081E05F517D746EE5437F87" = @("Riviera - Yakusoku no Chi Riviera (J)", "OK")
}

# --- ROMs (ficheros sueltos o carpetas). -LiteralPath: los nombres llevan [ ] (GoodTools) ---
$lista = New-Object System.Collections.Generic.List[string]
foreach ($r in $Roms) {
    if (Test-Path -LiteralPath $r -PathType Container) {
        Get-ChildItem -LiteralPath $r -Recurse -File | Where-Object { $_.Extension -match '^\.(ws|wsc)$' } |
            ForEach-Object { $lista.Add($_.FullName) }
    } elseif (Test-Path -LiteralPath $r -PathType Leaf) {
        if ($r -match '\.(ws|wsc)$') { $lista.Add((Get-Item -LiteralPath $r).FullName) }
        else { Write-Warning "No es una ROM de WonderSwan (.ws/.wsc): $r" }
    } else { Write-Warning "No existe: $r" }
}
if ($lista.Count -eq 0) { Write-Host "No hay ninguna ROM .ws / .wsc"; exit 1 }

# La Dreamcast tiene 16 MB de RAM: una ROM de mas de 8 MB (solo Beat Mania, 16 MB) no cabe entera; el emulador la
# lee del disco por partes (bancos de 64 KB) segun la necesita.
foreach ($g in @($lista | Where-Object { (Get-Item -LiteralPath $_).Length -gt 8MB })) {
    Write-Host "  [i]  $(Split-Path $g -Leaf)  -> ROM grande ($([math]::Round((Get-Item -LiteralPath $g).Length / 1MB)) MB): se leera del disco por partes; puede ir algo justa de velocidad" -ForegroundColor Yellow
}

Write-Host ""
Write-Host "Comprobando ROMs..."
foreach ($f in $lista) {
    $n = Split-Path $f -Leaf
    $sha = (Get-FileHash -LiteralPath $f -Algorithm SHA1).Hash
    if ($conocidas.ContainsKey($sha)) {
        $c = $conocidas[$sha]
        switch ($c[1]) {
            "OK"      { Write-Host "  [OK] $n  -> version probada: $($c[0])" -ForegroundColor Green }
            "MALA"    { Write-Host "  [!!] $n  -> VOLCADO DEFECTUOSO ($($c[0])): usa la version buena" -ForegroundColor Red }
            "TRAINER" { Write-Host "  [!]  $n  -> version con trainer ($($c[0])): mejor la original" -ForegroundColor Yellow }
        }
    } else {
        Write-Host "  [?]  $n  -> no esta en la lista de versiones probadas (puede funcionar igual)" -ForegroundColor Yellow
        Write-Host "       SHA1 $sha"
    }
}

# --- nombres dentro del disco: ISO9660 basico (mayusculas, max. 30 caracteres) ---
function NombreIso([string]$f, $usados) {
    $b = [IO.Path]::GetFileNameWithoutExtension($f)
    $e = [IO.Path]::GetExtension($f).ToUpper()
    $b = ($b -replace '\s*[\(\[].*$', '')                      # fuera "(J) [M]..."
    $b = ($b.ToUpper() -replace '[^A-Z0-9]+', '_').Trim('_')
    if (-not $b) { $b = "JUEGO" }
    $max = 30 - $e.Length
    if ($b.Length -gt $max) { $b = $b.Substring(0, $max).Trim('_') }
    $nom = $b + $e; $i = 2
    while ($usados.Contains($nom)) { $s = "_$i"; $nom = $b.Substring(0, [Math]::Min($b.Length, $max - $s.Length)) + $s + $e; $i++ }
    [void]$usados.Add($nom)
    return $nom
}

$primera = $lista[0]
if ($lista.Count -eq 1) {
    $base = [IO.Path]::GetFileNameWithoutExtension($primera)
    $titulo = ($base -replace '\s*[\(\[].*$', '')
    if ($base.Length -gt 60) { $base = $base.Substring(0, 60).TrimEnd() }    # carpeta y .cdi: rutas cortas (cdi4dc.exe no admite rutas de mas de 260)
} else {
    $base = "WonderSwan"
    $titulo = "WONDERSWAN"
}
$out = Join-Path (Split-Path -Parent $primera) "$base - Dreamcast"
[void][IO.Directory]::CreateDirectory($out)
$gdiDir = Join-Path $out "GDI"
[void][IO.Directory]::CreateDirectory($gdiDir)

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

# --- IP.BIN con el titulo (campo "software name": 128 bytes en 0x80) ---
function IpConTitulo([string]$origen, [string]$destino) {
    $ip = [IO.File]::ReadAllBytes($origen)
    $t = (($titulo.ToUpper() -replace '[^ -~]', '?') + (" " * 128)).Substring(0, 128)
    for ($i = 0; $i -lt 128; $i++) { $ip[0x80 + $i] = [byte][char]$t[$i] }
    [IO.File]::WriteAllBytes($destino, $ip)
}

$vol = ($titulo.ToUpper() -replace '[^A-Z0-9_]', '_')
if ($vol.Length -gt 32) { $vol = $vol.Substring(0, 32) }

function Ficheros([string]$primero) {
    $d = New-Object 'System.Collections.Generic.Dictionary[string,string]'
    $usados = New-Object 'System.Collections.Generic.HashSet[string]'
    [void]$usados.Add("1ST_READ.BIN")
    [WsIso]::Rr.Clear()
    foreach ($f in $lista) {
        $iso = NombreIso $f $usados
        $d[$iso] = $f
        [WsIso]::Rr[$iso.ToUpperInvariant()] = [IO.Path]::GetFileName($f)     # nombre real (Rock Ridge): largo, con espacios y acentos
    }
    $d["1ST_READ.BIN"] = $primero
    return , $d                          # la coma evita que PowerShell lo convierta en una lista de pares
}

$tmp = Join-Path $out "tmp"
[void][IO.Directory]::CreateDirectory($tmp)
try {
    # --- CDI: CD-R de dos sesiones (audio + datos desde el sector 11702), 1ST_READ.BIN codificado ---
    $nomCdi = ($base -replace '[\\/:*?"<>|]', '_') + ".cdi"
    $cdi = Join-Path $out $nomCdi
    Write-Host ""
    Write-Host "Creando CDI (CD-R)..."
    $ipc = Join-Path $tmp "IP_CDI.BIN"; IpConTitulo (Join-Path $dc "IP_CDI.BIN") $ipc
    $iso = Join-Path $tmp "datos.iso"
    [WsIso]::Build((Ficheros (Join-Path $dc "1ST_READ_CDI.BIN")), $ipc, $iso, 11702, $vol)
    $log = & $cdi4dc $iso $cdi 2>&1
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $cdi)) { $log | Out-String | Write-Host; throw "cdi4dc ha fallado" }

    # --- GDI: GD-ROM (GDEMU, Flycast): pista 3 desde el sector 45000, 1ST_READ.BIN sin codificar ---
    Write-Host "Creando GDI (GDEMU / emuladores)..."
    $ipg = Join-Path $tmp "IP_GDI.BIN"; IpConTitulo (Join-Path $dc "IP_GDI.BIN") $ipg
    [WsIso]::Build((Ficheros (Join-Path $dc "1ST_READ.BIN")), $ipg, (Join-Path $gdiDir "track03.iso"), 45000, $vol)
    Copy-Item -LiteralPath (Join-Path $dc "track01.iso") -Destination $gdiDir -Force
    Copy-Item -LiteralPath (Join-Path $dc "track02.raw") -Destination $gdiDir -Force
    Set-Content -LiteralPath (Join-Path $gdiDir "disc.gdi") -Encoding ASCII -Value @(
        "3",
        "1 0 4 2048 track01.iso 0",
        "2 450 0 2352 track02.raw 0",
        "3 45000 4 2048 track03.iso 0"
    )
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

$mb = [math]::Round((Get-Item -LiteralPath $cdi).Length / 1MB, 1)
Write-Host ""
Write-Host "Listo ($($lista.Count) ROM):" -ForegroundColor Green
Write-Host "  CD-R: $cdi ($mb MB)  -> grabalo con ImgBurn, Alcohol 120% o DiscJuggler"
Write-Host "  GDI : $gdiDir\disc.gdi  -> copia la carpeta GDI a tu GDEMU o abrelo en Flycast"
