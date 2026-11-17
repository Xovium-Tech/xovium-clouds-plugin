#include "Config.hh"
#include <gz/gui/Application.hh>
#include <gz/gui/GuiEvents.hh>
#include <gz/gui/MainWindow.hh>
#include <gz/gui/Plugin.hh>
#include <gz/plugin/Register.hh>
#include <QPointer>
#include <QQuickWindow>
#include <QRunnable>
#include <iostream>

namespace clouds {
class XoviumCloudsGui final : public gz::gui::Plugin {
 public:
  ~XoviumCloudsGui() override {
    if (main) main->removeEventFilter(this);
    if (window && renderer) {
      auto job = QRunnable::create([r=renderer] { r->clear(); });
      window->scheduleRenderJob(job,QQuickWindow::AfterRenderingStage);
      window->update();
    }
  }
 protected:
  void LoadConfig(const tinyxml2::XMLElement *element) override {
    title = "Xovium Clouds";
    try {
      renderer = std::make_shared<Renderer>(readSettings([&](const char *key) {
        auto *e = element ? element->FirstChildElement(key) : nullptr;
        return e && e->GetText() ? e->GetText() : "";
      }));
    } catch (const std::invalid_argument &e) {
      std::cerr << "[XoviumClouds] " << e.what() << '\n';
      return;
    }
    main = gz::gui::App()->findChild<gz::gui::MainWindow *>();
    if (!main) return;
    window = main->QuickWindow();
    QObject::connect(window,&QQuickWindow::sceneGraphInvalidated,this,
        [r=renderer]{ r->clear(); },Qt::DirectConnection);
    main->installEventFilter(this);
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (event->type() == gz::gui::events::PreRender::kType) renderer->update();
    return gz::gui::Plugin::eventFilter(obj,event);
  }
 private:
  QPointer<gz::gui::MainWindow> main;
  QPointer<QQuickWindow> window;
  std::shared_ptr<Renderer> renderer;
};
}
GZ_ADD_PLUGIN(clouds::XoviumCloudsGui, gz::gui::Plugin)
