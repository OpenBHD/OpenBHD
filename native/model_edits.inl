// BHDMOD01 is generated from project assets by native/mod_convert.py.
// Only the camera and shadow passes consume replacements.
namespace {
struct ModelReader {
    const Bytes &bytes;
    size_t pos = 8;
    static void require(bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid model override data");
    }
    uint32_t word(uint32_t max) {
        auto v = get<uint32_t>(bytes, pos);
        pos += 4;
        require(v <= max);
        return v;
    }
    float value(float max) {
        auto v = get<float>(bytes, pos);
        pos += 4;
        require(std::isfinite(v) && std::abs(v) <= max);
        return v;
    }
    std::shared_ptr<const Bytes> image(bool optional) {
        auto w = word(2048), h = word(2048);
        if (optional && !w && !h)
            return {};
        size_t size = std::size_t(w) * h * 4;
        require(w && h && size <= bytes.size() - pos);
        auto b = std::make_shared<Bytes>(12 + size);
        std::memcpy(b->data(), "RGBA", 4);
        std::memcpy(b->data() + 4, bytes.data() + pos - 8, 8 + size);
        pos += size;
        return b;
    }
    Triangle material() {
        float metal = value(1), rough = value(1);
        require(metal >= 0 && rough >= 0);
        Triangle tri{};
        tri.object = -1;
        tri.cutout = true;
        tri.color = 0xffffff;
        tri.texture = image(false);
        auto normal = image(true), orm = image(true), ao = image(true);
        if (MaterialLoad::current) {
            auto surface = std::make_shared<Surface>(metal, rough, *tri.texture);
            surface->normalMap = normal;
            surface->ormMap = orm;
            surface->occlusionMap = ao;
            tri.surface = surface;
        }
        return tri;
    }
};

void applyModels(World &world, const Bytes &bytes) {
    ModelReader r{bytes};
    r.require(bytes.size() >= 12 && bytes.size() <= 64 * 1024 * 1024 &&
              !std::memcmp(bytes.data(), "BHDMOD01", 8));
    auto count = r.word(128);
    r.require(count > 0);
    unsigned last = 0;
    size_t total = 0, instances = 0;
    while (count--) {
        auto type = r.word(65535), faces = r.word(100000), num = r.word(128);
        r.require(type > last && models.count(type) && num && (faces || num == 1));
        last = type;
        std::vector<Triangle> materials;
        for (unsigned i = 0; i < num; i++)
            materials.push_back(r.material());
        auto mesh = std::make_shared<Mesh>();
        double radius = 0;
        total += faces;
        r.require(total <= 200000 && faces <= (bytes.size() - r.pos) / 100);
        mesh->reserve(faces);
        for (unsigned i = 0; i < faces; i++) {
            auto t = materials[r.word(num - 1)];
            int j = 0;
            for (auto p : {&t.a, &t.b, &t.c}) {
                *p = {r.value(2048), r.value(2048), r.value(2048)};
                t.uv[j] = {r.value(32768), r.value(32768), 0};
                t.normals[j++] = unitNormal({r.value(2), r.value(2), r.value(2)});
                radius = std::max(radius, std::sqrt(dot(*p, *p)));
            }
            mesh->push_back(t);
        }
        for (auto &obj : world.objects) {
            if (unsigned(obj.type) != type)
                continue;
            if (!faces && mesh->empty()) {
                total += obj.mesh->size();
                r.require(total <= 200000);
                *mesh = *obj.mesh;
                radius = obj.radius;
                for (auto &t : *mesh) {
                    t.texture = materials.front().texture;
                    t.surface = materials.front().surface;
                    t.cutout = true;
                }
            }
            instances += mesh->size();
            r.require(instances <= 8000000);
            obj.visual = mesh;
            obj.visualRadius = radius;
        }
    }
    r.require(r.pos == bytes.size());
}
} // namespace
