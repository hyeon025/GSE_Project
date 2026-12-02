# 마을 제단과 전투장 환경

정적 로우폴리 모델 33개를 추가했다. Blender 원본에서 메시를 편집하고 같은 폴더의 개별 GLB를 가져올 수 있다. 마을 미리보기에는 기존 나무와 돌담 등 일부 주변 에셋을 함께 배치했다.

| 구역 | 에셋 | 편집용 원본 |
|---|---|---|
| 마을 제단 주변 | 제단, 유물 받침과 유물 조각, 석등, 우물, 석재 보행로, 짧은 잔디, 길가 잔디, 약초 | [Sacred.blend](../VillageRefresh/Sacred/Sacred.blend) |
| 전투장 지형 | 각 테마의 바닥, 직선, 곡선, 삼거리, 사거리 | [ArenaRefresh_Terrain.blend](Terrain/ArenaRefresh_Terrain.blend) |
| 전투장 잔디·장애물 | 습격전의 밟힌 잔디·부서진 방책·그을린 통나무, 붉은 예배당의 포석 틈 풀·낮은 석벽·쓰러진 기둥, 태초의 묘지의 잿빛 풀·기운 묘석·판석 잔해 | [ArenaRefresh_Dressing.blend](Dressing/ArenaRefresh_Dressing.blend) |

[마을 배치](../VillageRefresh/Sacred/VillageSacred_Preview.png) · [마을 에셋 확대](../VillageRefresh/Sacred/VillageSacred_Catalog.png) · [전투장 배치](ArenaRefresh_Preview.png) · [전투장 에셋 확대](ArenaRefresh_Catalog.png)

## 배치 기준

- Blender는 +Z가 위, -Y가 앞이다. 개별 GLB는 +Y가 위, +Z가 앞이다.
- 마을 포석길은 4×4m, 길 입구 폭은 1.65m다. Blender에서 -Y와 +Y 끝을 열어 기존 마을 직선 흙길에 연결한다.
- 전투장 타일은 4×4m, 길 입구 폭은 1.9m다. Blender 기준 직선은 -Y/+Y, 곡선은 -Y/+X, 삼거리는 -Y/+Y/+X, 사거리는 네 방향이 열린다. 타일 중심을 4m 간격으로 놓고 90도 단위로 회전한다.
- 유물 조각은 받침과 별도 파일이다. 전투장 풀과 장애물도 바닥에서 분리되어 있다. 장애물을 길 가장자리에 배치하면 중앙 시야를 유지할 수 있다.

GLB 33개를 확인했고, 길 타일의 연결 높이와 접점 재질을 검사했다. 전투장 세 곳과 마을 제단 주변의 배치 예시는 실제 GLB를 Blender로 불러와 렌더링했다. 실제 월드 배치와 충돌 판정은 별도 적용 단계다.
