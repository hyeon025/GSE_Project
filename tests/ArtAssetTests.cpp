#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include "../SimpleGame/ArtAsset.h"
#include "../SimpleGame/IsometricView.h"
#include "../SimpleGame/RenderMeshCache.h"
#include "../SimpleGame/Dependencies/json.hpp"

void Finite(const std::vector<Art::Triangle>& mesh)
{
    assert(!mesh.empty());
    for (const auto& face : mesh)
    {
        for (const auto& p : face.points)
        {
            assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        }
    }
}

void CheckArmorMaterials(const Art::Library& library, const std::shared_ptr<Art::Model>& rig)
{
    using Finish = Art::ArmorFinish;
    using Materials = Art::ArmorMaterials;
    struct Case
    {
        const char* slot;
        int index;
        Finish Materials::*part;
        Finish finish;
    };
    const Case cases[] = {
        {"Headgear", 1, &Materials::helmet, Finish::Leather},
        {"Headgear", 2, &Materials::helmet, Finish::Iron},
        {"Headgear", 2, &Materials::helmet, Finish::Steel},
        {"Torso", 3, &Materials::torso, Finish::Leather},
        {"Torso", 2, &Materials::torso, Finish::Iron},
        {"Torso", 2, &Materials::torso, Finish::Steel},
        {"Arms", 3, &Materials::torso, Finish::Leather},
        {"Arms", 2, &Materials::torso, Finish::Iron},
        {"Arms", 2, &Materials::torso, Finish::Steel},
        {"Legs", 1, &Materials::legs, Finish::Cloth},
        {"Legs", 2, &Materials::legs, Finish::Leather},
        {"Legs", 3, &Materials::legs, Finish::Steel},
        {"Feet", 2, &Materials::boots, Finish::Cloth},
        {"Feet", 1, &Materials::boots, Finish::Leather},
        {"Feet", 1, &Materials::boots, Finish::Steel}
    };
    for (const auto& test : cases)
    {
        const auto mesh = library.Part(test.slot, test.index)->mesh;
        Materials materials;
        materials.*test.part = test.finish;
        const auto base = rig->Sample(mesh, "Run", .23);
        const auto equipped = rig->SampleMeshes({mesh}, "Run", .23, true, 0, false, materials);
        assert(equipped.size() == base.size());
        const auto& rgb = Art::ArmorPalette(test.finish)[2];
        bool foundBaseColor = false;
        // Other equipped slots must not tint the original outfit after removal.
        Materials others{Finish::Iron, Finish::Leather, Finish::Cloth, Finish::Steel};
        others.*test.part = Finish::None;
        const auto restored = rig->SampleMeshes({mesh}, "Run", .23, true, 0, false, others);
        assert(restored.size() == base.size());
        for (size_t i = 0; i < base.size(); ++i)
        {
            const auto& a = base[i];
            const auto& b = equipped[i];
            assert(restored[i].color == a.color && restored[i].paletteRole == a.paletteRole);
            for (int k = 0; k < 3; ++k)
            {
                assert(a.points[k].x == b.points[k].x && a.points[k].y == b.points[k].y &&
                       a.points[k].z == b.points[k].z);
            }
            if (a.color != b.color || a.paletteRole != b.paletteRole)
            {
                assert(a.paletteRole != Art::PaletteRole::Skin && b.paletteRole == Art::PaletteRole::None);
                if (b.color[0] == Art::Styles::Linear(rgb[0]) && b.color[1] == Art::Styles::Linear(rgb[1]) &&
                    b.color[2] == Art::Styles::Linear(rgb[2])) foundBaseColor = true;
            }
        }
        assert(foundBaseColor);
    }
}

int main()
{
    Art::Library library;
    assert(library.Error().empty());
    for (const char* id : {"SM_ENV_Hall_Interior", "SM_ENV_Hall_Counter", "SM_ENV_Hall_Chair", "SM_ENV_Hall_Vault"})
    {
        const auto* asset = library.Find(id);
        assert(asset);
        const auto triangles = library.Load(*asset)->Sample(asset->mesh, "", 0);
        Finite(triangles);
        // The static hall is drawn at yaw 0. Its one-sided faces are culled before cache upload.
        size_t visible = 0;
        for (const auto& f : triangles)
        {
            const auto& p = f.points[0];
            const auto& q = f.points[1];
            const auto& r = f.points[2];
            const Art::Vec3 a{q.x - p.x, p.z - q.z, q.y - p.y}, b{r.x - p.x, p.z - r.z, r.y - p.y};
            const double facing = -(a.y * b.z - a.z * b.y) * IsometricView::AxisY -
                (a.z * b.x - a.x * b.z) * IsometricView::AxisX +
                (a.x * b.y - a.y * b.x) * 2 * IsometricView::GroundDepth / IsometricView::HeightScale;
            if (f.doubleSided || facing > 0) ++visible;
        }
        assert(visible > 0 && visible * 3 <= RenderMeshCache::MaxVertices);
    }
    auto parts = library.Recipe(1);
    assert(parts.size() >= 6);
    assert(library.Part("Head", 1) && !library.Part("Head", 0));
    const auto* part = library.Part("Head", 1);
    auto source = library.Load(*part);
    CheckArmorMaterials(library, source);
    assert(source == library.Load(*part));
    auto bind = source->Sample(part->mesh, "", 0);
    Finite(bind);
    const auto* legs = library.Part("Legs", 1);
    assert(legs);
    const auto seatedHead = source->SampleMeshes({part->mesh}, "", 0, false, 0, true);
    const auto legModel = library.Load(*legs);
    const auto standingLegs = legModel->Sample(legs->mesh, "", 0);
    const auto seatedLegs = legModel->SampleMeshes({legs->mesh}, "", 0, false, 0, true);
    Finite(seatedHead);
    Finite(seatedLegs);
    assert(seatedHead.size() == bind.size() && seatedLegs.size() == standingLegs.size());
    assert(seatedHead.front().points[0].y + .10f < bind.front().points[0].y);
    const auto foremost = [](const std::vector<Art::Triangle>& faces)
    {
        float result = -100;
        for (const auto& face : faces)
        {
            for (const auto& point : face.points) result = std::max(result, point.z);
        }
        return result;
    };
    assert(foremost(seatedLegs) > foremost(standingLegs) + .13f);
    // Shared head morphs change only facial features and remain valid under skinning.
    std::set<std::uint64_t> expressions;
    for(unsigned expression=0;expression<Art::Styles::ExpressionCount;++expression)
    {
        auto face=source->Sample(part->mesh,"Run",.23,true,expression);
        Finite(face);assert(face.size()==bind.size());
        std::uint64_t hash=14695981039346656037ull;
        for(const auto& t:face)for(const auto& p:t.points)
        {
            const auto* bytes=reinterpret_cast<const unsigned char*>(&p);
            for(size_t i=0;i<sizeof(p);++i)hash=(hash^bytes[i])*1099511628211ull;
        }
        assert(expressions.insert(hash).second);
    }
    auto hair=library.Part("Hair",1);
    auto defaultHair=source->Sample(hair->mesh,"Run",.23);
    auto expressiveHair=source->Sample(hair->mesh,"Run",.23,true,3);
    assert(defaultHair.size()==expressiveHair.size());
    for(size_t i=0;i<defaultHair.size();++i)for(int k=0;k<3;++k)
    {
        const auto& a=defaultHair[i].points[k];const auto& b=expressiveHair[i].points[k];
        assert(a.x==b.x && a.y==b.y && a.z==b.z);
    }
    assert(!library.PlayerRecipe().empty() && library.PlayerRecipe()!=library.Recipe(0));
    for (unsigned hair = 1; hair <= 5; ++hair)
    {
        for (unsigned outfit = 1; outfit <= 6; ++outfit)
        {
            auto playerParts = library.PlayerRecipe(hair, outfit);
            assert(playerParts.size() == 7);
            assert(playerParts[0] == library.Part("Head", 2)->id);
            assert(playerParts[1] == library.Part("Hair", hair)->id);
            assert(playerParts[2] == library.Part("Torso", outfit)->id);
        }
    }
    assert(library.PlayerRecipe(0, 1).empty() && library.PlayerRecipe(1, 7).empty());
    if (!source->Clips().empty())
    {
        for (const auto& clip : source->Clips())
        {
            Finite(source->Sample(part->mesh, clip.name, clip.duration * .37));
            Finite(source->Sample(part->mesh, clip.name, clip.duration + 1, false));
        }
        auto again = source->Sample(part->mesh, "", 0);
        assert(bind.size() == again.size());
        assert(bind.front().points[0].x == again.front().points[0].x);
        assert(bind.front().points[0].y == again.front().points[0].y);
        assert(bind.front().points[0].z == again.front().points[0].z);
        auto loopA = source->Sample(part->mesh, "Walk", .25);
        double duration = 0;
        for (const auto& clip : source->Clips())
        {
            if (clip.name == "Walk")
            {
                duration = clip.duration;
            }
        }
        auto loopB = source->Sample(part->mesh, "Walk", .25 + duration);
        assert(std::abs(loopA[0].points[0].y - loopB[0].points[0].y) < .0001f);
    }
    // Import every currently cataloged static asset, not only one representative triangle.
    std::ifstream catalogFile((library.Root() + L"\\Catalog\\mesh_catalog.json").c_str());
    nlohmann::json catalog;
    catalogFile >> catalog;
    for (const auto& entry : catalog.at("assets"))
    {
        const auto* asset = library.Find(entry.at("asset_id").get<std::string>());
        assert(asset);
        Finite(library.Load(*asset)->Sample(asset->mesh, "", 0));
    }
    for (const char* id : {"MOB_Wolf", "MOB_Boar", "MOB_Bear", "MOB_Stag", "MOB_Goat", "MOB_Hare", "MOB_AshenRevenant"})
    {
        const auto* asset = library.Find(id);
        if (!asset)
        {
            continue;
        }
        auto model = library.Load(*asset);
        assert(!model->Clips().empty());
        for (const auto& clip : model->Clips())
        {
            Finite(model->Sample("", clip.name, clip.duration * .43, false));
        }
    }
    bool rejected = false;
    try
    {
        source->Sample("missing_mesh", "", 0);
    }
    catch (const std::exception&)
    {
        rejected = true;
    }
    assert(rejected);
    // A whole modular actor must match separate part sampling, including order/materials.
    std::vector<std::string> meshes;
    for (const auto& id : parts)
    {
        const auto* asset = library.Find(id);
        assert(library.Load(*asset) == source);
        meshes.push_back(asset->mesh);
    }
    for (const std::string clip : {std::string(), std::string("Run"), std::string("Turn_L90")})
    {
        auto combined = source->SampleMeshes(meshes, clip, .37, false);
        size_t index = 0;
        for (const auto& mesh : meshes)
            for (const auto& face : source->Sample(mesh, clip, .37, false))
            {
                const auto& actual = combined.at(index++);
                assert(actual.color == face.color && actual.doubleSided == face.doubleSided);
                for (int k = 0; k < 3; ++k)
                {
                    assert(actual.points[k].x == face.points[k].x);
                    assert(actual.points[k].y == face.points[k].y);
                    assert(actual.points[k].z == face.points[k].z);
                }
            }
        assert(index == combined.size());
    }
    rejected = false;
    try { source->SampleMeshes({part->mesh, "missing_mesh"}, "Run", .1); }
    catch (const std::exception&) { rejected = true; }
    assert(rejected);
    std::cout << "Art asset regression checks passed\n";
}
