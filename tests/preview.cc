// Deterministic chase-camera preview. Uses the user's local Xovium model.
// Output is raw RGB, 1280x720, 30 fps. This is a camera path, not PX4 control.
#include "Clouds.hh"
#include <gz/common/Mesh.hh>
#include <gz/common/MeshManager.hh>
#include <gz/common/SubMesh.hh>
#include <gz/rendering/Camera.hh>
#include <gz/rendering/Image.hh>
#include <gz/rendering/Light.hh>
#include <gz/rendering/Mesh.hh>
#include <gz/rendering/Material.hh>
#include <gz/rendering/RenderEngine.hh>
#include <gz/rendering/RenderingIface.hh>
#include <gz/rendering/Scene.hh>
#include <gz/rendering/Visual.hh>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
  if (argc!=3) {
    std::cerr << "Usage: cloud_preview XOVIUM_MODELS_DIR OUT.rgb\n";
    return 2;
  }
  using namespace gz::rendering;
  auto *enginePtr = engine(ENGINE_LIBRARY);
  if (!enginePtr) return 1;
  auto scene = enginePtr->CreateScene("preview");
  scene->SetAmbientLight({.39,.45,.55});
  auto sun = scene->CreateDirectionalLight();
  sun->SetDirection(-.5,.2,-.9);
  sun->SetDiffuseColor(1,.95,.9);
  sun->SetCastShadows(false);
  scene->RootVisual()->AddChild(sun);
  auto camera = scene->CreateCamera();
  scene->RootVisual()->AddChild(camera);
  camera->SetImageWidth(1280);
  camera->SetImageHeight(720);
  camera->SetAspectRatio(1280./720.);
  camera->SetHFOV(1.40);
  camera->SetNearClipPlane(.06);
  camera->SetFarClipPlane(6500);
  camera->SetAntiAliasing(4);
  auto plane = scene->CreateVisual();
  scene->RootVisual()->AddChild(plane);
  const auto meshes = std::filesystem::canonical(argv[1]) / "rc_cessna/meshes";
  const auto paint = [&](float r,float g,float b) {
    auto m = scene->CreateMaterial();
    m->SetDiffuse(r,g,b);
    m->SetAmbient(r,g,b);
    m->SetEmissive(0,0,0);
    m->SetSpecular(.06,.06,.06);
    m->SetRoughness(.54);
    m->SetMetalness(.06);
    return m;
  };
  auto orange = paint(.9,.17,.025), navy = paint(.025,.055,.12), cream = paint(.77,.74,.66);
  const MaterialPtr livery[] = {navy,navy,cream,navy,cream,orange,cream,navy,orange,orange,navy,cream,orange};
  const auto load = [&](int id) {
    const auto path = meshes / ("visual_"+std::to_string(id)+".obj");
    auto *model = gz::common::MeshManager::Instance()->Load(path.string());
    if (!model) throw std::runtime_error(path.string());
    for (unsigned j=0; j<model->SubMeshCount(); ++j) {
      auto sub = model->SubMeshByIndex(j).lock();
      if (sub->NormalCount()!=sub->VertexCount()) sub->RecalculateNormals();
    }
    return scene->CreateMesh(model);
  };
  for (int id : {0,3,7,8,9,10,11}) {
    auto mesh = load(id);
    if (!mesh) return 1;
    auto part = scene->CreateVisual();
    part->AddGeometry(mesh);
    for (unsigned j=0; j<mesh->SubMeshCount(); ++j)
      mesh->SubMeshByIndex(j)->SetMaterial(id ? navy : livery[j%13],false);
    part->SetLocalPosition(.07,0,-.08);
    part->SetLocalScale(.1,.1,.1);
    plane->AddChild(part);
  }
  auto prop = scene->CreateVisual();
  prop->AddGeometry(load(2));
  prop->SetMaterial(navy,false);
  prop->SetLocalPosition(.22,0,0);
  plane->AddChild(prop);
  clouds::Renderer clouds;
  auto image = camera->CreateImage();
  std::ofstream out(argv[2],std::ios::binary);
  for (int i=0; i<540; ++i) {
    const double t = i/30.;
    const double sim = 5*t;
    const double x = -1030 + t*98;
    const double y = x*.58+80*std::sin(.4*t);
    const double z = 230 + t*31 - 35*std::sin(.54*t);
    const double heading = std::atan2(.58*98+32*std::cos(.4*t),98.);
    const double pitch = -std::atan2(31-18.9*std::cos(.54*t),114.);
    const double roll = .27*std::sin(.4*t);
    const double direction = heading + .17*std::sin(.53*t+.3);
    const double look = -.135 + .023*t;
    scene->SetTime(std::chrono::milliseconds(int(sim*1000)));
    plane->SetLocalPosition(x,y,z);
    plane->SetLocalRotation(roll,pitch,heading);
    prop->SetLocalRotation(gz::math::Quaterniond(sim*38,0,0)*
                           gz::math::Quaterniond(0,1.570796,-1.570796));
    camera->SetLocalPosition(x-2.10*std::cos(direction),y-2.10*std::sin(direction),
                             z+2.10*std::tan(look+.105));
    camera->SetLocalRotation(roll*.5,look,direction);
    clouds.update(scene);
    camera->Capture(image);
    out.write(image.Data<char>(),image.MemorySize());
    if (!out) return 1;
  }
  auto frames = clouds.frames();
  clouds.clear();
  enginePtr->DestroyScene(scene);
  return frames==540 ? 0 : 1;
}
