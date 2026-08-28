# simple-updater 사용 가이드

Unreal 게임 **콘텐츠**(pak / IoStore / 셰이더 / 영상)만 바이너리 델타로 업데이트합니다.  
게임 프로세스가 먼저 뜨고, 부트에서 패치를 받은 다음 오버레이의 파일만 마운트합니다.

실행 파일, DLL, APK, IPA는 이 업데이터가 만지지 않습니다. 그건 인스톨러/스토어 몫입니다.

관련 문서:

- [PROTOCOL.md](PROTOCOL.md) — CDN 레이아웃과 서명
- [UE_PACKAGING.md](UE_PACKAGING.md) — 패치가 작아지도록 패키징하는 방법
- [UE_INTEGRATION.md](UE_INTEGRATION.md) — 엔진에 붙이는 요약

---

## 1. 한 줄로 보면

```
스테이징 빌드
  → updater-pack inventory / diff / publish
  → 정적 CDN (nginx, S3, CloudFront)
  → 게임 부트에서 updater_run()
  → patch_dir 오버레이에 적용
  → mount_list만 마운트
```

두 디렉터리를 구분합니다.

| 경로 | 의미 | 예 |
|------|------|-----|
| `base_dir` | 설치본. **읽기 전용**. 절대 덮어쓰지 않음 | `MyGame/Content/Paks` |
| `patch_dir` | 쓰기 가능 오버레이. 패치는 여기만 기록 | `Saved/Paks` 또는 `Patches/` |

파일이 양쪽 다 있으면 오버레이가 이깁니다. 게임이 마운트할 목록은 최신 매니페스트(`mount_list`)입니다. 설치본에 남은 구버전 pak은 디스크에 남아 있어도 마운트하지 않습니다.

---

## 2. 빌드

필요 도구: CMake 3.24+, C++20 컴파일러, Ninja, libcurl, Python 3(테스트용).

```bash
git clone --recurse-submodules https://github.com/hgkim0105/simple-updater.git
cd simple-updater

cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

산출물:

| 파일 | 용도 |
|------|------|
| `build/updater-pack` | CI: 인벤토리, 디프, 퍼블리시, 로컬 적용 |
| `build/updater-host` | 게임 없이 C API를 돌려 보는 개발 호스트 |
| `build/libupdater.a` | 게임에 링크하는 정적 라이브러리 |
| `include/updater/updater.h` | C API |

---

## 3. 첫 배포 (권장 순서)

아래는 Win64 `live` 채널 예시입니다. 콘텐츠 디렉터리는 **스테이징된 Paks 폴더**를 가리키면 됩니다. exe는 자동으로 무시됩니다.

### 3.1 서명 키

```bash
./build/updater-pack keygen -o seed.key
# stdout에 공개키 hex가 출력됩니다. 게임에 이 값을 넣습니다.
```

- `seed.key`는 **비밀키**입니다. git에 넣지 말고 CI 시크릿으로만 씁니다.
- 공개키(64 hex 문자 = 32바이트)는 클라이언트에 하드코딩합니다.
- `keygen`은 지금 macOS/Linux만 지원합니다.

### 3.2 두 버전 인벤토리

```bash
./build/updater-pack inventory /builds/1.0.0/Paks -o dist/1.0.0.json \
  --version 1.0.0 --platform Win64 --channel live --key seed.key

./build/updater-pack inventory /builds/1.1.0/Paks -o dist/1.1.0.json \
  --version 1.1.0 --platform Win64 --channel live --key seed.key
```

`--version`은 클라이언트가 비교하는 문자열입니다. `1.0.0`처럼 일관된 태그를 쓰세요.

기본으로 건너뛰는 경로:

- `*.exe` `*.dll` `*.so` `*.dylib` `*.app/`
- `Binaries/` `Engine/Binaries/`
- `Saved/Logs/` `*.log` `.DS_Store` `.updater/`

### 3.3 패치 패키지

```bash
./build/updater-pack diff \
  --old-dir /builds/1.0.0/Paks \
  --new-dir /builds/1.1.0/Paks \
  --old-manifest dist/1.0.0.json \
  --new-manifest dist/1.1.0.json \
  --out-dir dist/patches/1.0.0__1.1.0
```

결과:

```
dist/patches/1.0.0__1.1.0/
  patch.json
  deltas/0.hdiff      # 큰 변경 파일
  files/<blake3>      # 추가·통째 교체 파일
```

동작 규칙:

- 내용이 같으면 `keep`
- 사라진 파일은 `delete` (오버레이에서만 지움)
- 새 파일은 `add`
- 둘 다 있고 `min(old,new) < 256 KiB` 이면 `replace` (풀 파일)
- 그 이상이면 HDiffPatch 델타. 델타가 새 파일의 90% 이상이면 다시 `replace`

### 3.4 정적 CDN에 올리기

```bash
./build/updater-pack publish \
  --cdn-root ./cdn \
  --channel live \
  --platform Win64 \
  --manifest dist/1.1.0.json \
  --files-from /builds/1.1.0/Paks \
  --patch-src dist/patches/1.0.0__1.1.0 \
  --key seed.key
```

`--patch-src`는 생략 가능합니다. 없으면 클라이언트는 바뀐 파일을 CAS 풀 다운로드로 받습니다.

생성된 트리:

```
cdn/live/Win64/
  latest.json
  versions/1.1.0/manifest.json
  files/ab/abcd...          # BLAKE3 콘텐츠 주소
  patches/1.0.0__1.1.0/patch.json
  patches/1.0.0__1.1.0/deltas/0.hdiff
```

이 폴더를 그대로 HTTP로 서빙합니다. 서버 로직은 없습니다.

```bash
# 로컬 확인
python3 -m http.server 8000 --directory ./cdn
```

클라이언트 `--cdn` / `cdn_base` 값은 **채널·플랫폼까지 포함한 접두사**입니다.

```
http://127.0.0.1:8000/live/Win64
https://cdn.example.com/live/Win64
```

### 3.5 게임 없이 한 번 돌려보기

설치본이 `1.0.0`이고 오버레이는 비어 있다고 가정합니다.

```bash
./build/updater-host \
  --base-dir /builds/1.0.0/Paks \
  --patch-dir /tmp/SavedPaks \
  --cdn http://127.0.0.1:8000/live/Win64 \
  --public-key <keygen이 출력한 hex> \
  --platform Win64
```

성공하면 stdout에 마운트할 상대경로가 한 줄씩 나옵니다. stderr에는 `check` / `download` / `apply` / `verify` 진행이 찍힙니다.

공개키를 빼면 서명을 검증하지 않습니다. 개발용입니다. 배포 빌드에는 반드시 넣으세요.

---

## 4. 로컬만 (CDN 없이)

네트워크 없이 패치가 맞는지 보려면:

```bash
./build/updater-pack apply \
  --base-dir /builds/1.0.0/Paks \
  --patch-dir /tmp/SavedPaks \
  --patch-src dist/patches/1.0.0__1.1.0

./build/updater-pack verify /tmp/SavedPaks \
  --manifest dist/1.1.0.json \
  --base-dir /builds/1.0.0/Paks
```

`verify`에 `--base-dir`을 주면 **베이스 ∪ 오버레이**를 최신 매니페스트와 비교합니다. 빼면 `dir` 한곳만 봅니다.

베이스 디렉터리의 바이트는 변하지 않아야 합니다.

---

## 5. 클라이언트가 패치를 고르는 방식

1. `{cdn_base}/latest.json`을 받아 서명 확인
2. `patch_dir/.updater/local.json`의 현재 버전과 비교
3. 이미 최신이고 파일 해시가 맞으면 끝
4. `patches/{현재}__{최신}/patch.json`이 있고, 받을 용량이 바뀐 파일 풀 크기의 70% 이하면 그 패치를 사용
5. 아니면 매니페스트 기준으로 해시가 다른 파일만 `files/{앞2자}/{blake3}`에서 풀 다운로드
6. 오버레이에 적용 → 해시 검증 → `local.json` 갱신 → `mount_list` 반환

구버전이 너무 오래되어 전용 패치가 없으면 풀 파일로 복구됩니다. `N×N` 패치를 미리 만들 필요는 없습니다. 직전 버전 패치 + 최신 CAS 파일만 있으면 됩니다.

---

## 6. Unreal에 붙이기

권장 배치:

1. 부트 맵 = 패처 UI. **콘텐츠 pak은 아직 마운트하지 않음**
2. `libupdater`를 링크하고 `include/updater/updater.h`를 사용
3. 공개키 hex를 바이너리에 넣음

```c
#include "updater/updater.h"

static void on_progress(void* user, const char* phase, uint64_t done, uint64_t total) {
  (void)user;
  // phase: "check" | "download" | "apply" | "verify"
  // UMG 진행률에 done/total 반영
}

void StartPatch() {
  UpdaterConfig cfg = {
      .base_dir = "/absolute/path/to/Content/Paks",
      .patch_dir = "/absolute/path/to/Saved/Paks",
      .cdn_base = "https://cdn.example.com/live/Win64",
      .public_key_hex = "0124...abcd",  /* 64 hex chars */
      .platform = "Win64",
  };

  Updater* u = updater_create(&cfg);
  if (!u) return;

  if (updater_run(u, on_progress, nullptr) != 0) {
    /* updater_last_error(u) */
    if (updater_needs_restart(u)) {
      /* 마운트된 pak이 잠겨 적용 실패. 프로세스 재시작 */
    }
    updater_destroy(u);
    return;
  }

  const char** paths = NULL;
  int n = 0;
  updater_mount_list(u, &paths, &n);
  for (int i = 0; i < n; ++i) {
    /* patch_dir/paths[i] 가 있으면 그걸, 없으면 base_dir/paths[i] 를 MountPak */
  }
  updater_destroy(u);
  /* 본편 맵 로드 */
}
```

경로 매핑:

| 설정 | Unreal |
|------|--------|
| `base_dir` | `FPaths::ProjectContentDir() / "Paks"` |
| `patch_dir` | `FPaths::ProjectSavedDir() / "Paks"` 또는 전용 `Patches/` |
| `platform` | `Win64` `Linux` `Mac` `Android` `IOS` |

엔진 기본 우선순위는 `Content/Paks`가 `Saved/Paks`보다 높을 수 있습니다. **자동 검색에 맡기지 말고 `mount_list`만 명시적으로 마운트**하세요.

PC와 모바일은 같은 모델입니다.

- 모바일 스토어 앱 = 얇은 바이너리 + 부트 UI + `libupdater`
- 콘텐츠는 샌드박스 writable 디렉터리로 받음

Android JNI는 `src/android/jni.cpp` (`com.simpleupdater.Updater`).  
iOS는 `src/ios/UpdaterBridge.h` / `UpdaterBridge.mm`.

더 짧은 체크리스트는 [UE_INTEGRATION.md](UE_INTEGRATION.md).

---

## 7. CLI 레퍼런스

공통: 실패 시 종료 코드 1, 메시지는 stderr.

### `keygen`

```bash
updater-pack keygen -o seed.key
```

stdout: 공개키 hex.

### `inventory`

```bash
updater-pack inventory <콘텐츠디렉터리> -o manifest.json \
  [--version VER] [--platform PLATFORM] [--channel live] [--key seed.key]
```

### `diff`

```bash
updater-pack diff \
  --old-dir DIR --new-dir DIR \
  --old-manifest JSON --new-manifest JSON \
  --out-dir DIR
```

### `publish`

```bash
updater-pack publish \
  --cdn-root DIR --channel live --platform PLATFORM \
  --manifest JSON --files-from DIR \
  [--patch-src DIR] --key seed.key
```

### `apply`

```bash
updater-pack apply --base-dir DIR --patch-dir DIR --patch-src DIR
```

### `verify`

```bash
updater-pack verify DIR --manifest JSON [--base-dir DIR]
```

### `updater-host`

```bash
updater-host --base-dir DIR --patch-dir DIR \
  --cdn URL [--public-key HEX] [--platform Win64]
```

`--patch-dir`과 `--cdn`은 필수. `--base-dir`은 생략 가능(전부 오버레이에서 받는 경우).

---

## 8. 플랫폼 값

`inventory` / `publish` / 클라이언트 `platform`을 같게 맞춥니다.

| 값 | 대상 |
|----|------|
| `Win64` | Windows |
| `Linux` | Linux |
| `Mac` | macOS |
| `Android` | Android |
| `IOS` | iOS |

채널은 임의 문자열입니다. 관례는 `live`, `staging`.

---

## 9. 운영 메모

**새 버전을 올릴 때**

1. 새 스테이징 폴더를 `inventory`
2. **직전 버전**과의 `diff`만 만들면 됩니다
3. `publish` (최신 매니페스트 + 모든 최신 파일 CAS + 직전→최신 패치)
4. CDN에 `cdn/` 트리를 동기화. `latest.json`이 새 버전을 가리키는 순간부터 클라이언트가 따라옵니다

**롤백**

- `latest.json`을 이전 매니페스트로 다시 publish
- 다운그레이드는 보통 풀 파일 다운로드입니다 (델타는 단방향)
- 오버레이(`patch_dir`)를 지우면 설치 시점 콘텐츠로 돌아갑니다

**패치가 너무 클 때**

pak 내부 파일 순서가 빌드마다 바뀌면 델타 ≈ 풀 파일입니다. [UE_PACKAGING.md](UE_PACKAGING.md)대로 Pak/IoStore order를 고정하고, 자주 바뀌는 콘텐츠는 별도 pakchunk로 나누세요.

**보안**

- CDN은 신뢰하지 않습니다. 매니페스트 서명 + 파일 BLAKE3만 신뢰합니다
- `seed.key` 유출 시 키를 재발급하고 클라이언트를 스토어/인스톨러로 올려 공개키를 교체해야 합니다
- 매니페스트의 경로는 상대경로만 허용됩니다. `..`, 절대경로, 백슬래시는 거부합니다

---

## 10. 문제 해결

| 증상 | 볼 곳 |
|------|--------|
| `signature mismatch` | 공개키가 `keygen` stdout과 다른지, 다른 `seed.key`로 publish했는지 |
| `http 404` | `cdn_base`가 `.../live/Win64`까지 포함하는지, `latest.json`이 그 아래에 있는지 |
| `hash mismatch after download` | publish `--files-from`이 매니페스트를 만든 트리와 같은지 |
| `target is locked` / `needs_restart` | 콘텐츠 pak을 마운트한 뒤에 패치함. 부트에서 먼저 `updater_run` |
| `verify`가 keep 파일을 missing | `--base-dir`을 빼먹음. 오버레이에는 바뀐 파일만 있음 |
| 구 pak이 그대로 로드됨 | 엔진 자동 마운트를 쓰고 있음. `mount_list`만 마운트 |
| 인벤토리에 exe가 보임 | 경로가 `Binaries/` 규칙과 다른지 확인. 기본적으로 `*.exe`는 제외됨 |

적용 중 상태는 `patch_dir/.updater/` 아래에 있습니다.

```
patch_dir/.updater/
  local.json     # 현재 적용된 버전
  dl/            # 다운로드 임시
  tmp/ bak/      # 적용 저널 (성공 후 삭제)
```
