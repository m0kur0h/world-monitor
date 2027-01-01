// 人工衛星と探査機の立体モデル。形は実物の構成をもとに計算で組み立てる。
// 機体の座標: +X=進行方向 +Y=軌道面に垂直 +Z=地球の方向。最大の張り出しがおよそ1
#pragma once
#include <string>
#include <vector>

struct SatVertex { float p[3], n[3], uv[2], mat, rot; };      // rot=1: 太陽を追って Y 軸まわりに回る部分
enum SatMat { MatWhite = 0, MatGold = 1, MatCell = 2, MatDark = 3, MatMetal = 4, MatPanelBack = 5, MatMirror = 6, MatShield = 7 };
enum SatModelId { ModelGeneric, ModelIss, ModelStarlink, ModelNav, ModelEarthObs, ModelGeo, ModelTiangong, ModelHubble, ModelDeepDish, ModelWebb, ModelRocket, ModelCapsule, ModelProbe, ModelOneWeb, SatModelCount };

std::vector<SatVertex> buildSatModel(int id);                 // 三角形の並び
int satModelFor(const std::wstring& name, int kind);          // kind は kSatKinds の番号
int probeModelFor(int horizonsId);
