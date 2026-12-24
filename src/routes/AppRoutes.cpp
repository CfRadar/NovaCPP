// [STARTER-EXAMPLE] Replace or remove this file when building your own app.
#include "routes/AppRoutes.hpp"
#include "pages/HomePage.hpp"

void registerAppRoutes(np::NovaBuilder& app) {
    app.route("/", renderHomePage);

    app.get("/favicon.ico", [](const httplib::Request&, httplib::Response& res) {
        res.set_redirect("/assets/NovaCPP.png", 302);
    });

    app.json("/api/status", [](const httplib::Request&) -> np::JsonResponse {
        return np::JsonResponse::ok(R"({"status":"online","version":"5.0.1","framework":"NovaCPP"})");
    });
}
