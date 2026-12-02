# 마을 환경 리워크

마을의 지면·도로, 장애물, 길가 사건에 쓰는 정적 로우폴리 모델 17종이다. 기존 집과 나무는 마을 조합 미리보기에 배치 예시로 사용했다. 이 폴더는 편집·내보내기용 아트 원본이며, 게임 내 배치와 충돌·상호작용 판정은 적용 단계에서 다룬다.

- [마을 배치 미리보기](VillageRefresh_Preview.png) · [모델 카탈로그](VillageRefresh_Catalog.png)

| 폴더 | 편집용 Blender | 개별 GLB |
|---|---|---|
| `Terrain/` | [Terrain.blend](Terrain/Terrain.blend) | 7종. 초지, 다진 흙, 직선길, 곡선길, T자길, 사거리, 돌 패치 |
| `Obstacles/` | [VillageRefresh_Obstacles.blend](Obstacles/VillageRefresh_Obstacles.blend) | 7종. 바위, 돌무더기, 부서진 울타리, 무너진 담, 상자, 통, 길가 목재 |
| `Encounter/` | [Encounter.blend](Encounter/Encounter.blend) | 3종. [부상당한 행인](Encounter/SM_NPC_VR_WoundedTraveler.glb), [보급 수레](Encounter/SM_ENV_VR_SupplyCart.glb), [길가 야영지](Encounter/SM_ENV_VR_RoadsideCamp.glb) |

부상당한 행인은 등과 팔이 지면을 받치는 자세에 지친 표정과 간결한 붕대를 더했다. GLB는 16파트, 3,946삼각형이다. 보급 수레와 길가 야영지는 편집용 원본의 부품 77개와 46개를 각각 9개 기능 그룹으로 묶어 내보냈다. 내보낸 삼각형 수는 수레 3,684개, 야영지 1,424개다.

## 배치 기준

- Blender 좌표는 +Z가 위, -Y가 앞이다. 개별 GLB는 +Y가 위, +Z가 앞이다.
- 지면과 도로 타일은 4 × 4 m다. Blender에서 접점은 Z=0, 길 중심 폭은 1.65 m이며, 타일을 Z축으로 90도씩 회전해 잇는다.
- Blender에서 직선길은 ±Y, 곡선길은 -Y와 +X, T자길은 ±Y와 +X, 사거리는 ±X와 ±Y로 열린다.
- 돌 패치는 길의 연결 타일과 별개의 낮은 오버레이다. 다진 흙 길 위에 배치하며, 돌 아래쪽이 지면에 일부 묻히도록 만들었다.

## 확인

GLB 17종의 메시·재질, 파트 이름과 삼각형을 검사했다. 세 폴더의 내보내기는 모두 스킨·애니메이션이 없는 정적 GLB다. 초지와 다진 흙 타일의 바깥 경계에서 높이와 재질이 일치하는 것을 확인했다. 장애물 GLB 7종을 Blender로 다시 가져와 지면 높이 0에 정렬되는 것을 확인했다.
