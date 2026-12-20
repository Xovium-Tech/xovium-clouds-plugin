#include "Config.hh"
#include <gz/plugin/Register.hh>
#include <gz/sim/System.hh>
#include <gz/sim/rendering/Events.hh>
#include <sdf/Element.hh>
#include <iostream>

namespace clouds {
class System final : public gz::sim::System, public gz::sim::ISystemConfigure {
 public:
  void Configure(const gz::sim::Entity &, const std::shared_ptr<const sdf::Element> &sdf,
                 gz::sim::EntityComponentManager &, gz::sim::EventManager &events) override {
    try {
      renderer = std::make_unique<Renderer>(readSettings([&](const char *key) {
        return sdf && sdf->HasElement(key) ? sdf->Get<std::string>(key) : std::string{};
      }));
    } catch (const std::invalid_argument &e) {
      std::cerr << "[XoviumClouds] " << e.what() << '\n';
      return;
    }
    pre = events.Connect<gz::sim::events::SceneUpdate>([this]{ renderer->update(); });
    end = events.Connect<gz::sim::events::RenderTeardown>([this]{ renderer->clear(); });
  }
 private:
  std::unique_ptr<Renderer> renderer;
  gz::common::ConnectionPtr pre, end;
};
}
GZ_ADD_PLUGIN(clouds::System, gz::sim::System, gz::sim::ISystemConfigure)
GZ_ADD_PLUGIN_ALIAS(clouds::System, "xovium::Clouds")
