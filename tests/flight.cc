#include "Config.hh"
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <gz/rendering/ogre2/Ogre2Camera.hh>
#include <Compositor/Pass/PassScene/OgreCompositorPassScene.h>
#include <OgreSceneManager.h>
#include <gz/rendering/Camera.hh>
#include <gz/rendering/Geometry.hh>
#include <gz/rendering/Image.hh>
#include <gz/rendering/Material.hh>
#include <gz/rendering/RenderEngine.hh>
#include <gz/rendering/RenderingIface.hh>
#include <gz/rendering/Scene.hh>
#include <gz/rendering/Visual.hh>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <unistd.h>

namespace {
using namespace gz::rendering;
using Clock = std::chrono::steady_clock;

// Ogre runs listeners in registration order. Bracket just our cloud pass,
// measuring GPU timestamps without introducing synchronization into the plugin.
struct Stamp : Ogre::Camera::Listener {
  GLuint id;
  Stamp() { glGenQueries(1,&id); }
  ~Stamp() override { glDeleteQueries(1,&id); }
  void cameraPostRenderScene(Ogre::Camera *camera) override {
    auto *pass = camera->getSceneManager()->getCurrentCompositorPass();
    if (pass && pass->getType()==Ogre::PASS_SCENE &&
        static_cast<const Ogre::CompositorPassScene *>(pass)->getDefinition()->mFirstRQ==2)
      glQueryCounter(id,GL_TIMESTAMP);
  }
  GLuint64 read() const {
    GLuint64 result;
    glGetQueryObjectui64v(id,GL_QUERY_RESULT,&result);
    return result;
  }
};

void check(bool pass, const char *why) {
  if (!pass) throw std::runtime_error(why);
}

long rss() {
  long total, pages;
  std::ifstream("/proc/self/statm") >> total >> pages;
  return pages * sysconf(_SC_PAGESIZE) / 1024;
}

int fds() {
  return std::distance(std::filesystem::directory_iterator("/proc/self/fd"), {});
}

CameraPtr camera(const ScenePtr &scene, unsigned width, unsigned height) {
  auto c = scene->CreateCamera();
  scene->RootVisual()->AddChild(c);
  c->SetImageWidth(width);
  c->SetImageHeight(height);
  c->SetAspectRatio(double(width)/height);
  c->SetHFOV(1.74);
  c->SetAntiAliasing(4);
  c->SetNearClipPlane(.1);
  c->SetFarClipPlane(6000);
  return c;
}

void save(const Image &image, const std::string &name) {
  if (!std::getenv("CLOUD_CAPTURE")) return;
  std::ofstream out(name+".ppm",std::ios::binary);
  out << "P6\n" << image.Width() << " " << image.Height() << "\n255\n";
  out.write(image.Data<char>(),image.MemorySize());
  check(out.good(),"Failed to save frame");
}

void flight(int count, int cycles) {
  auto *e = engine(ENGINE_LIBRARY);
  check(e,"Ogre2 failed to load");
  auto scene = e->CreateScene("flight");
  scene->SetBackgroundColor({.1,.2,.3});
  scene->SetAmbientLight({1,1,1});
  auto cam = camera(scene,1280,960);
  auto box = scene->CreateVisual();
  box->AddGeometry(scene->CreateBox());
  box->SetLocalPosition(6,0,440);
  box->SetLocalScale(1,2,1);
  auto material = scene->CreateMaterial();
  material->SetDiffuse(1,0,0);
  material->SetAmbient(1,0,0);
  material->SetEmissive(1,0,0);
  box->SetMaterial(material);
  scene->RootVisual()->AddChild(box);
  cam->SetLocalPosition(0,0,440);
  Image image = cam->CreateImage();
  cam->Capture(image);
  save(image,"baseline");
  const auto center = (image.Width()*image.Height()/2+image.Width()/2)*3;
  const auto pixel = [&] {return image.Data<unsigned char>()+center;};
  check(pixel()[0]>150 && pixel()[1]<100,"Missing foreground marker");
  std::cout << "PID " << getpid() << " GPU " << glGetString(GL_RENDERER) << std::endl;
  clouds::Settings s;
  if (std::getenv("CLOUD_DIVISOR")) s.divisor = std::stoi(std::getenv("CLOUD_DIVISOR"));
  if (std::getenv("CLOUD_SAMPLES")) s.samples = std::stoi(std::getenv("CLOUD_SAMPLES"));
  clouds::Renderer render(s);
  render.update(scene);
  cam->Capture(image);
  save(image,"foreground");
  check(render.frames()==1,"No camera render callback");
  check(pixel()[0]>150 && pixel()[1]<100,"Clouds covered foreground marker");
  scene->DestroyVisual(box);
  cam->Capture(image);
  save(image,"inside");
  check(pixel()[0]>105 && pixel()[1]>105 && pixel()[2]>110,"No cloud interior");
  cam->SetLocalPosition(-710,0,50);
  cam->SetLocalRotation(0,-.28,0);
  cam->Capture(image);
  save(image,"below");
  cam->SetLocalPosition(-800,40,430);
  cam->SetLocalRotation(0,-.08,0);
  cam->Capture(image);
  save(image,"edge");
  cam->SetLocalPosition(-750,-80,930);
  cam->SetLocalRotation(0,.39,0);
  cam->Capture(image);
  save(image,"above");
  cam->SetLocalPosition(-990,-1050,215);
  cam->SetLocalRotation(0,-.17,.77);
  cam->Capture(image);
  save(image,"approach");
  cam->SetLocalPosition(-475,-950,705);
  cam->SetLocalRotation(-.16,.2,1.3);
  cam->Capture(image);
  save(image,"bank");
  cam->SetLocalPosition(0,0,1200);
  cam->SetLocalRotation(0,1.570796,0);
  cam->Capture(image);
  save(image,"down");
  check(glGetError()==GL_NO_ERROR,"GL error in captures");
  render.clear();

  auto bench = [&](bool on) {
    auto *native = std::dynamic_pointer_cast<Ogre2Camera>(cam)->OgreCamera();
    Stamp begin, end;
    native->addListener(&begin);
    if (on) render.update(scene);
    native->addListener(&end);
    std::vector<double> times, gpu;
    gpu.reserve(count);
    times.reserve(count);
    long startRss=0, peak=0;
    int startFds=0;
    const int warmup = std::min(count,300);
    for (int i=-warmup; i<count; ++i) {
      double phase = (i%600)/600.0 * 6.28318530718;
      cam->SetLocalPosition(1350*std::sin(phase),135*std::sin(2*phase),460+455*std::sin(2*phase));
      cam->SetLocalRotation(.1*std::sin(phase),-.3*std::cos(2*phase),phase);
      scene->SetTime(std::chrono::milliseconds(33*(i+warmup)));
      if (i==0) { startRss = rss(); startFds = fds(); }
      auto before = Clock::now();
      if (on) render.update(scene);
      cam->Update();
      glFinish();
      auto after = Clock::now();
      if (i>=0) gpu.push_back((double(end.read())-double(begin.read()))*1e-6);
      if (i>=0) times.push_back(std::chrono::duration<double,std::milli>(after-before).count());
      if (i>=0 && i%100==0) peak=std::max(peak,rss());
      if (i>=0 && i%3000==0)
        std::cout << "sample on=" << on << " frame=" << i << " rss_KiB=" << rss() << " fds=" << fds() << std::endl;
    }
    native->removeListener(&begin);
    native->removeListener(&end);
    std::sort(gpu.begin(),gpu.end());
    std::sort(times.begin(),times.end());
    std::cout << "clouds=" << on << " frames=" << count << " median_ms=" << times[count/2]
              << " p95_ms=" << times[count*95/100]
              << " pass_gpu_median_ms=" << gpu[count/2] << " pass_gpu_p95_ms=" << gpu[count*95/100] << " rss_delta_KiB=" << rss()-startRss
              << " peak_delta_KiB=" << peak-startRss << " fd_delta=" << fds()-startFds << std::endl;
    check(fds()<=startFds,"File descriptor growth");
    check(rss()-startRss < 16384,"More than 16 MiB RSS growth after warmup");
    check(glGetError()==GL_NO_ERROR,"GL error in flight");
    if (on) check(render.frames()==unsigned(count+warmup),"Wrong draw count");
    render.clear();
  };
  bench(false);
  bench(true);
  long cycleRss = 0;
  int cycleFds = 0;
  for (int i=0; i<cycles; ++i) {
    if (i==10) { cycleRss = rss(); cycleFds = fds(); }
    auto other = camera(scene,640,360);
    render.update(scene);
    check(render.cameras()==2,"Camera registration");
    cam->Update();
    other->Update();
    check(render.frames()==2,"Camera updates");
    scene->DestroySensor(other);
    check(render.cameras()==1,"Stale camera listener");
    render.clear();
    check(render.cameras()==0,"Renderer detach");
    if (i%10==0) std::cout << "cycle=" << i << " rss_KiB=" << rss() << " fds=" << fds() << std::endl;
  }
  if (cycles>10) {
    std::cout << "cycles=" << cycles << " rss_delta_KiB=" << rss()-cycleRss
              << " fd_delta=" << fds()-cycleFds << std::endl;
    check(rss()-cycleRss < 16384 && fds()<=cycleFds,"Repeated recreation grew resources");
  }
  check(glGetError()==GL_NO_ERROR,"GL error on camera recreation");
  e->DestroyScene(scene);
}
}
int main(int argc, char **argv) {
  try {
    flight(argc>1 ? std::max(1,std::stoi(argv[1])) : 600,argc>2 ? std::stoi(argv[2]) : 3);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
}
