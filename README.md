# simple-updater

Unreal 게임 **콘텐츠**(pak / IoStore / shaders)용 바이너리 diff 업데이터.
게임이 뜬 뒤 `libupdater`가 쓰기 가능한 오버레이에 패치를 적용하고, 그 파일만 마운트합니다.
실행 파일·APK·IPA는 패치하지 않습니다.

**사용법: [docs/USAGE.md](docs/USAGE.md)**

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

- [CDN 프로토콜](docs/PROTOCOL.md)
- [UE 패키징](docs/UE_PACKAGING.md)
- [UE 연동 요약](docs/UE_INTEGRATION.md)
