#include "Clouds.hh"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <gz/rendering/RenderingIface.hh>
#include <gz/rendering/Scene.hh>
#include <gz/rendering/ogre2/Ogre2Camera.hh>
#include <Compositor/Pass/PassScene/OgreCompositorPassScene.h>
#include <OgreCamera.h>
#include <OgreRoot.h>
#include <OgreSceneManager.h>

namespace clouds {
void Settings::validate() const {
  if (!(base >= -10000 && base <= 30000 && thickness >= 20 && thickness <= 5000 &&
        density > 0 && density <= .3 && range >= 100 && range <= 30000 &&
        std::abs(east) <= 150 && std::abs(north) <= 150 &&
        samples >= 8 && samples <= 96 && divisor >= 1 && divisor <= 4))
    throw std::invalid_argument("Cloud settings outside supported range");
}

struct Renderer::Impl final : Ogre::Camera::Listener {
  Settings settings;
  Volume volume;
  std::weak_ptr<gz::rendering::Scene> scene;
  std::vector<Ogre::Camera *> cameras;
  double time = 0;
  bool failed = false;

  void cameraDestroyed(Ogre::Camera *camera) override {
    cameras.erase(std::remove(cameras.begin(),cameras.end(),camera),cameras.end());
  }

  void cameraPostRenderScene(Ogre::Camera *camera) override {
    // The second scene pass is after opaque geometry and sky but before
    // MSAA resolve, optical effects, image readback and GUI overlays.
    auto *pass = camera->getSceneManager()->getCurrentCompositorPass();
    if (failed || !pass || pass->getType()!=Ogre::PASS_SCENE ||
        static_cast<const Ogre::CompositorPassScene *>(pass)->getDefinition()->mFirstRQ != 2 ||
        camera->getProjectionType()!=Ogre::PT_PERSPECTIVE) return;
    auto *rs = Ogre::Root::getSingleton().getRenderSystem();
    if (rs->getName().find("OpenGL") == std::string::npos) {
      std::cerr << "[XoviumClouds] Requires Ogre2 OpenGL\n";
      failed = true;
      return;
    }
    const auto *vp = camera->getLastViewport();
    if (!vp || !vp->getActualWidth() || !vp->getActualHeight()) return;
    const auto &s = settings;
    const auto &pos = camera->getDerivedPosition();
    const auto &rotation = camera->getDerivedOrientation();
    const auto &proj = camera->getProjectionMatrix();
    // Ogre renders into GL textures with a vertically flipped projection.
    const auto x = rotation * Ogre::Vector3(1/proj[0][0],0,0);
    const auto y = rotation * Ogre::Vector3(0,-1/proj[1][1],0);
    const auto z = rotation * Ogre::Vector3(proj[0][2]/proj[0][0],proj[1][2]/proj[1][1],-1);
    View view;
    view.width = vp->getActualWidth();
    view.height = vp->getActualHeight();
    view.nearClip = camera->getNearClipDistance();
    view.farClip = camera->getFarClipDistance();
    if (view.farClip <= view.nearClip) view.farClip = 1e9f;
    view.reverse = rs->isReverseDepth();
    // The joint period of 4800, 288 and 96 m is 14.4 km.
    view.origin = {float(std::remainder(pos.x-s.east*time,14400.)),
                   float(std::remainder(pos.y-s.north*time,14400.)),pos.z-s.base};
    view.basis = {x.x,x.y,x.z, y.x,y.y,y.z, z.x,z.y,z.z};
    try {
      volume.draw(s, view);
      if (volume.frames == 1)
        std::cout << "[XoviumClouds] Rendering " << s.samples << " samples, 1/" << s.divisor
                  << " resolution at " << s.base << " m" << std::endl;
    } catch (const std::exception &error) {
      volume.clear();
      failed = true;
      std::cerr << "[XoviumClouds] Disabled: " << error.what() << '\n';
    }
  }
};

Renderer::Renderer(Settings s) : impl(std::make_unique<Impl>()) {
  s.validate();
  impl->settings = s;
}

Renderer::~Renderer() { clear(); }

void Renderer::update() {
  auto scene = impl->scene.lock();
  update(scene ? scene : gz::rendering::sceneFromFirstRenderEngine());
}

void Renderer::update(const gz::rendering::ScenePtr &scene) {
  if (!scene || !scene->IsInitialized()) return;
  impl->scene = scene;
  impl->time = std::chrono::duration<double>(scene->Time()).count();
  for (unsigned i=0; i<scene->SensorCount(); ++i) {
    auto cam = std::dynamic_pointer_cast<gz::rendering::Ogre2Camera>(scene->SensorByIndex(i));
    if (!cam || !cam->OgreCamera()) continue;
    auto &list = impl->cameras;
    if (std::find(list.begin(),list.end(),cam->OgreCamera()) != list.end()) continue;
    list.push_back(cam->OgreCamera());
    cam->OgreCamera()->addListener(impl.get());
  }
}

void Renderer::clear() {
  for (auto *cam : impl->cameras) cam->removeListener(impl.get());
  impl->cameras.clear();
  impl->scene.reset();
  impl->volume.clear();
  impl->failed = false;
}

unsigned long Renderer::frames() const { return impl->volume.frames; }
size_t Renderer::cameras() const { return impl->cameras.size(); }
}
