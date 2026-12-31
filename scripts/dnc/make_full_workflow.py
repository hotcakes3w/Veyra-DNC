#!/usr/bin/env python3
"""Creates .github/workflows/windows-build-dnc.yml from the repository's own windows-build.yml.

Run from the repository root:   py make_full_workflow.py
The original workflow is left untouched, so merging a new upstream version never conflicts with it; run this again after an update
to regenerate the copy. The copy reproduces the build options of the official release (PS5 Remote Play, PC streaming, Xbox streaming,
"Performance Optimized" VFG / RIFE) and differs from the original in exactly these ways:
  * name, trigger (manual run, a push of this file on a daynight-* branch, or a `dnc-v*` tag) and concurrency group
  * early steps that stage, at the commits pinned in scripts/remoteplay/dependency-lock.json and scripts/moonlight/dependency-lock.json:
    - the signature-verified NuGet headers of ONNX Runtime DirectML 1.24.4 and DirectML 1.15.4
    - the patched Chiaki tree (13 patches + provenance check) and a clean Chiaki checkout
    - the moonlight-common-c checkout (with its submodules)
  * a cached vcpkg step for the static libraries those need (Opus, OpenSSL, json-c, libevent, miniupnpc, SDL3, libdatachannel, WebView2)
    and the protoc / pkgconf tools
  * the matching configure options
  * `-- -k 0` on the build command, so that every compile error shows up in one run
  * vcpkg steps retry (4 attempts, growing pauses) and their binary caches are saved even when the job fails, so a retry resumes
"""
import os, re, sys
SRC = '.github/workflows/windows-build.yml'; DST = '.github/workflows/windows-build-dnc.yml'
if not os.path.isfile(SRC): sys.exit('%s not found: run this from the repository root' % SRC)
raw = open(SRC, 'rb').read().decode('utf-8', errors='surrogateescape')
crlf = raw.count('\r\n'); lf = raw.count('\n') - crlf
if crlf and lf: sys.exit('mixed line endings in %s' % SRC)
eol = '\r\n' if crlf else '\n'; t = raw.replace('\r\n', '\n')
errors = []
def sub(pattern, repl, text, count=1, flags=0):
    new, n = re.subn(pattern, lambda m: repl(m) if callable(repl) else repl, text, flags=flags)
    if n != count: errors.append('pattern found %dx, expected %dx: %r' % (n, count, pattern[:70]))
    return new

t = sub(r'(?m)^name: Windows build \(reproducible\)\s*$', 'name: Windows build (Veyra-DNC full)', t)
t = sub(r'\non:\n.*?\n(?=permissions:)',
        "\non:\n  workflow_dispatch:\n  push:\n    # Pushing this file on a daynight-* branch starts a build; a dnc-v* tag always does.\n    branches: ['daynight-*']\n    tags: ['dnc-v*']\n    paths:\n      - '.github/workflows/windows-build-dnc.yml'\n\n", t, flags=re.S)
t = sub(r'group: windows-build-\$\{\{ github\.ref \}\}', 'group: windows-build-dnc-${{ github.ref }}', t)

RETRY_FN = r"""function Invoke-VcpkgRetry {
            # gitlab.freedesktop.org (freetype sources) rate-limits CI machines with HTTP 429: wait and try again, vcpkg keeps what it already built.
            for ($try = 1; $try -le 4; $try++) {
              try { & C:\v\vcpkg.exe @args; return }
              catch { Write-Host "vcpkg failed (attempt $try of 4): $($_.Exception.Message)" }
              Start-Sleep -Seconds (120 * $try)
            }
            throw 'vcpkg failed after 4 attempts'
          }
"""
t = sub(r'(New-Item -ItemType Directory -Force C:\\vcache \| Out-Null\n)([ \t]*)',
        lambda m: m.group(1) + m.group(2) + RETRY_FN.replace('\n          ', '\n' + m.group(2)) + m.group(2), t)
t = sub(r'C:\\v\\vcpkg\.exe install --classic --overlay-ports=C:\\vcpkg-overlay', lambda m: 'Invoke-VcpkgRetry install --classic --overlay-ports=C:\\vcpkg-overlay', t)
# the binary cache keeps partial progress: unique key per attempt, restore from the newest older one, save even when the job failed
t = sub(r'(- name: Restore vcpkg binary cache.*?key: )(vcpkg-[^\n]*-v1)\n',
        lambda m: m.group(1) + m.group(2) + '-${{ github.run_id }}-${{ github.run_attempt }}\n          restore-keys: |\n            ' + m.group(2) + '\n', t, flags=re.S)
t = sub(r"(- name: Save vcpkg binary cache\n[ \t]*if: )(steps\.vcpkg-cache\.outputs\.cache-hit != 'true')(.*?key: )(vcpkg-[^\n]*-v1)\n",
        lambda m: m.group(1) + 'always() && ' + m.group(2) + m.group(3) + m.group(4) + '-${{ github.run_id }}-${{ github.run_attempt }}\n', t, flags=re.S)

EARLY = r"""- name: Stage ONNX Runtime DirectML and DirectML headers (NuGet, signature-verified)
        run: |
          New-Item -ItemType Directory -Force C:\nuget, C:\ort-dml\ort, C:\ort-dml\dml | Out-Null
          $pkgs = @(
            @{ Id = 'Microsoft.ML.OnnxRuntime.DirectML'; Version = '1.24.4'; Dest = 'ort' },
            @{ Id = 'Microsoft.AI.DirectML';             Version = '1.15.4'; Dest = 'dml' }
          )
          foreach ($p in $pkgs) {
            $lower = $p.Id.ToLowerInvariant()
            $file = "C:\nuget\$($p.Id).$($p.Version).nupkg"
            Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/$lower/$($p.Version)/$lower.$($p.Version).nupkg" -OutFile $file
            dotnet nuget verify $file --all
            "{0}  {1}" -f (Get-FileHash $file -Algorithm SHA256).Hash.ToLowerInvariant(), (Split-Path $file -Leaf) | Tee-Object -Append C:\nuget\SHA256SUMS.txt
            tar -xf $file -C (Join-Path C:\ort-dml $p.Dest)
          }
          foreach ($h in 'C:\ort-dml\ort\build\native\include\dml_provider_factory.h', 'C:\ort-dml\dml\include\DirectML.h') {
            if (-not (Test-Path -LiteralPath $h)) { throw "missing $h" }
          }

      - name: Stage pinned Chiaki (13 patches, provenance check) and moonlight-common-c
        run: |
          # Byte-exact checkouts: the provenance checks compare against the pinned trees.
          git config --global core.autocrlf false
          git config --global core.eol lf
          $lock = Get-Content scripts/remoteplay/dependency-lock.json -Raw | ConvertFrom-Json
          if (-not $lock.chiaki_repository -or -not $lock.chiaki_commit) { throw 'unexpected layout of scripts/remoteplay/dependency-lock.json' }
          $chiaki = 'C:\chiaki-src'; $stage = 'C:\chiaki-stage'
          git clone -q --no-checkout $lock.chiaki_repository $chiaki
          git -C $chiaki -c advice.detachedHead=false checkout -q $lock.chiaki_commit
          # verify-chiaki-stage.py checks the submodules of BOTH trees (clean and stage): each must be present at its pinned commit.
          git -C $chiaki submodule update --init --recursive
          if ((git -C $chiaki rev-parse HEAD).Trim() -ne $lock.chiaki_commit) { throw 'Chiaki checkout is not at the pinned commit' }
          if (git -C $chiaki status --porcelain --untracked-files=no) { throw 'Chiaki checkout is not clean' }
          git -C $chiaki worktree add --detach $stage $lock.chiaki_commit
          git -C $stage submodule update --init --recursive
          Get-ChildItem scripts/remoteplay/patches -Filter *.patch | Sort-Object Name | ForEach-Object {
            Write-Host "applying $($_.Name)"
            git -C $stage apply --whitespace=nowarn $_.FullName
          }
          python scripts/remoteplay/verify-chiaki-stage.py --stage $stage --clean $chiaki
          $ml = Get-Content scripts/moonlight/dependency-lock.json -Raw | ConvertFrom-Json
          if (-not $ml.moonlight_common_c.repository -or -not $ml.moonlight_common_c.commit) { throw 'unexpected layout of scripts/moonlight/dependency-lock.json' }
          $mlDir = 'C:\moonlight-common-c'
          git clone -q --no-checkout $ml.moonlight_common_c.repository $mlDir
          git -C $mlDir -c advice.detachedHead=false checkout -q $ml.moonlight_common_c.commit
          git -C $mlDir submodule update --init --recursive
          if ((git -C $mlDir rev-parse HEAD).Trim() -ne $ml.moonlight_common_c.commit) { throw 'moonlight-common-c is not at the pinned commit' }
          if (-not (Test-Path -LiteralPath resources/xbox-player/veyra-xbox-player.js)) { throw 'resources/xbox-player/veyra-xbox-player.js is missing' }

      - name: Install Qt ${{ env.QT_VERSION }}"""
t = sub(r'- name: Install Qt \$\{\{ env\.QT_VERSION \}\}', lambda m: EARLY, t)

LATE = r"""- name: Restore streaming dependencies cache (vcpkg)
        id: vcpkg-stream-cache
        uses: actions/cache/restore@5a3ec84eff668545956fd18022155c47e93e2684 # v4.2.3
        with:
          path: C:\vcache-stream
          key: vcpkg-stream-${{ env.VCPKG_COMMIT }}-v3-${{ github.run_id }}-${{ github.run_attempt }}
          restore-keys: |
            vcpkg-stream-${{ env.VCPKG_COMMIT }}-v

      - name: Build streaming dependencies (vcpkg, static) and the protoc / pkgconf tools
        env:
          VCPKG_BINARY_SOURCES: clear;files,C:\vcache-stream,readwrite
          VCPKG_DISABLE_METRICS: '1'
        run: |
          New-Item -ItemType Directory -Force C:\vcache-stream | Out-Null
          function Invoke-VcpkgRetry {
            for ($try = 1; $try -le 4; $try++) {
              try { & C:\v\vcpkg.exe @args; return }
              catch { Write-Host "vcpkg failed (attempt $try of 4): $($_.Exception.Message)" }
              Start-Sleep -Seconds (120 * $try)
            }
            throw 'vcpkg failed after 4 attempts'
          }
          # The Xbox code needs libdatachannel WITH media support (rtc::RtcpReceivingSession; the official build ships libsrtp).
          $dc = Get-Content C:\v\ports\libdatachannel\vcpkg.json -Raw | ConvertFrom-Json
          $features = @($dc.features.PSObject.Properties.Name)
          Write-Host "libdatachannel port features: $($features -join ', ')"
          $media = $features | Where-Object { $_ -match 'srtp|media' } | Select-Object -First 1
          if (-not $media) { throw ('libdatachannel port offers no media (SRTP) feature: ' + ($features -join ', ')) }
          # Static libraries (the product links the static CRT); protobuf and pkgconf are host tools.
          Invoke-VcpkgRetry install --classic --clean-after-build `
            'opus:x64-windows-static' 'openssl:x64-windows-static' 'json-c:x64-windows-static' `
            'libevent:x64-windows-static' 'miniupnpc:x64-windows-static' 'sdl3:x64-windows-static' `
            "libdatachannel[$media]:x64-windows-static" 'nlohmann-json:x64-windows-static' 'webview2:x64-windows-static' `
            'protobuf:x64-windows' 'pkgconf:x64-windows'
          $list = C:\v\vcpkg.exe list --classic
          $list | Write-Host
          if (-not ($list -match '(?m)^sdl3:x64-windows-static\s+3\.4\.14')) {
            throw ('SDL3 3.4.14 is required by scripts/remoteplay/dependency-lock.json; vcpkg provides: ' + (($list | Select-String '^sdl3:') -join ', '))
          }
          "C:\v\installed\x64-windows\tools\protobuf" >> $env:GITHUB_PATH
          "PKG_CONFIG_PATH=C:\v\installed\x64-windows-static\lib\pkgconfig;C:\v\installed\x64-windows-static\share\pkgconfig" >> $env:GITHUB_ENV
          python -m pip install --disable-pip-version-check protobuf

      - name: Save streaming dependencies cache (vcpkg)
        if: always() && steps.vcpkg-stream-cache.outputs.cache-hit != 'true'
        uses: actions/cache/save@5a3ec84eff668545956fd18022155c47e93e2684 # v4.2.3
        with:
          path: C:\vcache-stream
          key: vcpkg-stream-${{ env.VCPKG_COMMIT }}-v3-${{ github.run_id }}-${{ github.run_attempt }}

      - name: Stage CUDA driver headers (native VFG and VFX SR)"""
t = sub(r'- name: Stage CUDA driver headers \(native VFG and VFX SR\)', lambda m: LATE, t)

OPTS = ['-DVEYRA_ORT_DML_ROOT=C:/ort-dml', '-DVEYRA_ENABLE_REMOTEPLAY=ON', '-DVEYRA_ENABLE_MOONLIGHT=ON', '-DVEYRA_ENABLE_XBOX=ON',
        '-DVEYRA_RP_CHIAKI_SOURCE_DIR=C:/chiaki-stage', '-DVEYRA_RP_CHIAKI_VERIFY_DIR=C:/chiaki-src',
        '-DVEYRA_MOONLIGHT_SOURCE_DIR=C:/moonlight-common-c',
        '-DPROTOC=C:/v/installed/x64-windows/tools/protobuf/protoc.exe',
        '-DPKG_CONFIG_EXECUTABLE=C:/v/installed/x64-windows/tools/pkgconf/pkgconf.exe']
t = sub(r'(\n([ \t]*)-DVEYRA_BUILD_QML_UI=ON `)', lambda m: m.group(1) + ''.join('\n' + m.group(2) + o + ' `' for o in OPTS), t)
t = sub(r'(cmake --build C:\\b --parallel --target veyra_qml_ui veyra_virtualcam_components)', lambda m: m.group(1) + ' -- -k 0', t)
t = sub(r'"-DCMAKE_PREFIX_PATH=\$env:QT_ROOT_DIR"', lambda m: '"-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR;C:/v/installed/x64-windows-static"', t)
if errors:
    print('NOT WRITTEN - the original workflow does not look as expected:'); [print(' -', e) for e in errors]; sys.exit(1)
header = '# GENERATED by scripts/dnc/make_full_workflow.py from windows-build.yml - do not edit by hand; run the script again after an upstream update.\n'
open(DST, 'wb').write((header + t).replace('\n', eol).encode('utf-8', errors='surrogateescape'))
print('Wrote', DST)
