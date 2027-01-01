#include "brezel/world/scene_io.hpp"

#include "brezel/core/log.hpp"
#include "brezel/reflect/serialize.hpp"

#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace brezel {

namespace {

using json = nlohmann::json;

constexpr const char* kFormat = "brezel-scene";
constexpr int kVersion = 1;

reflect::TypeDesc struct_desc(const reflect::TypeInfo& type) {
    reflect::TypeDesc d;
    d.kind = reflect::Kind::Struct;
    d.type = &type;
    return d;
}

} // namespace

ComponentRegistry default_components() {
    ComponentRegistry registry;
    registry.add<Transform>(/*removable=*/false);
    return registry;
}

std::vector<Entity> save_order(const World& world) {
    // Pre-order walk, children in their order, so a parent always comes before its children.
    std::vector<Entity> order;
    std::vector<Entity> stack;
    const auto roots = world.roots();
    stack.assign(roots.rbegin(), roots.rend());
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        order.push_back(e);
        const auto kids = world.children(e);
        stack.insert(stack.end(), kids.rbegin(), kids.rend());
    }
    return order;
}

json world_to_json(const World& world, const ComponentRegistry& components) {
    const std::vector<Entity> order = save_order(world);

    std::unordered_map<Entity, usize> index;
    for (usize i = 0; i < order.size(); ++i) index[order[i]] = i;

    json entities = json::array();
    for (const Entity e : order) {
        json out = json::object();
        out["name"] = world.get<Name>(e).value;
        const Entity parent = world.parent(e);
        out["parent"] = parent == null_entity ? json(nullptr) : json(index.at(parent));

        json comps = json::object();
        for (const auto& entry : components.entries())
            if (const void* component = entry.get(world.registry(), e))
                comps[entry.type->name] = reflect::to_json_value(struct_desc(*entry.type), component);
        out["components"] = std::move(comps);
        entities.push_back(std::move(out));
    }

    return json{{"format", kFormat}, {"version", kVersion}, {"entities", std::move(entities)}};
}

std::string save_world(const World& world, const ComponentRegistry& components, int indent) {
    return world_to_json(world, components).dump(indent, ' ', false, json::error_handler_t::replace);
}

Result<void> world_from_json(World& world, const json& document, const ComponentRegistry& components) {
    if (!document.is_object()) return fail("scene: expected a JSON object");
    if (document.value("format", "") != kFormat) return fail(std::format("scene: not a {} file", kFormat));
    const auto version = document.find("version");
    if (version == document.end() || !version->is_number_integer()) return fail("scene: missing version");
    if (version->get<i64>() > kVersion)
        return fail(std::format("scene: version {} is newer than this build understands ({})", version->get<i64>(), kVersion));
    const auto entities = document.find("entities");
    if (entities == document.end() || !entities->is_array()) return fail("scene: missing entities list");

    // Build into a scratch world and swap it in only when everything is valid.
    World scratch;
    std::vector<Entity> created;
    created.reserve(entities->size());

    for (usize i = 0; i < entities->size(); ++i) {
        const json& item = (*entities)[i];
        const std::string where = std::format("entities[{}]", i);
        if (!item.is_object()) return fail(std::format("{}: expected an object", where));

        std::string name = "Entity";
        if (const auto n = item.find("name"); n != item.end()) {
            if (!n->is_string()) return fail(std::format("{}.name: expected a string", where));
            name = n->get<std::string>();
        }
        const Entity e = scratch.create(std::move(name));
        created.push_back(e);

        const auto comps = item.find("components");
        if (comps == item.end()) continue;
        if (!comps->is_object()) return fail(std::format("{}.components: expected an object", where));
        for (const auto& c : comps->items()) {
            const auto* entry = components.find(c.key());
            if (!entry) {
                BREZEL_WARN("scene", "{}: skipping unknown component '{}'", where, c.key());
                continue;
            }
            void* target = entry->add(scratch.registry(), e);
            if (auto r = reflect::from_json_value(struct_desc(*entry->type), target, c.value(),
                                                  std::format("{}.components.{}", where, c.key()));
                !r)
                return r;
        }
    }

    for (usize i = 0; i < entities->size(); ++i) {
        const auto p = (*entities)[i].find("parent");
        if (p == (*entities)[i].end() || p->is_null()) continue;
        const std::string where = std::format("entities[{}].parent", i);
        if (!p->is_number_unsigned() || p->get<u64>() >= created.size())
            return fail(std::format("{}: expected null or the index of another entity", where));
        const usize parent_index = p->get<usize>();
        if (parent_index == i) return fail(std::format("{}: an entity cannot be its own parent", where));
        if (!scratch.set_parent(created[i], created[parent_index]))
            return fail(std::format("{}: would make the hierarchy loop", where));
    }

    world = std::move(scratch);
    return {};
}

Result<void> load_world(World& world, std::string_view text, const ComponentRegistry& components) {
    const json parsed = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (parsed.is_discarded()) return fail("scene: the text is not valid JSON");
    return world_from_json(world, parsed, components);
}

Result<void> save_world_file(const World& world, const std::filesystem::path& path, const ComponentRegistry& components) {
    const std::string text = save_world(world, components);
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);

    std::filesystem::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return fail(std::format("cannot write '{}'", temp.string()));
        out << text << '\n';
        out.flush();
        if (!out) return fail(std::format("writing '{}' failed", temp.string()));
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return fail(std::format("cannot replace '{}'", path.string()));
    }
    return {};
}

Result<void> load_world_file(World& world, const std::filesystem::path& path, const ComponentRegistry& components) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail(std::format("cannot open '{}'", path.string()));
    std::stringstream buffer;
    buffer << in.rdbuf();
    return load_world(world, buffer.str(), components);
}

} // namespace brezel
