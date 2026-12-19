#include "editor.h"
#include "imgui.h"
#include <algorithm>

using namespace kiln;

namespace {
const Vec3 kAxes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
const Vec3 kSelected{1.0f, 0.60f, 0.20f};

/// Distance along the axis to the point that is closest to a ray.
float alongAxis(Vec3 origin, Vec3 axis, Vec3 from, Vec3 direction) {
    Vec3 w = origin - from;
    float b = dot(direction, axis), d = 1 - b * b;
    return d < 1e-4f ? 0 : (b * dot(direction, w) - dot(axis, w)) / d;
}

/// Hides the rounding errors of the way through a quaternion.
Vec3 tidy(Vec3 v) {
    for (int i = 0; i < 3; ++i) v[i] = std::round(v[i] * 100) / 100;
    return v;
}

float toSegment(ImVec2 p, ImVec2 a, ImVec2 b) {
    float x = b.x - a.x, y = b.y - a.y, l = x * x + y * y;
    float t = l > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / l, 0.0f, 1.0f) : 0;
    return std::hypot(p.x - a.x - x * t, p.y - a.y - y * t);
}
}  // namespace

Vec3 Editor::cameraForward() const {
    return {-std::sin(yaw_) * std::cos(pitch_), std::sin(pitch_), -std::cos(yaw_) * std::cos(pitch_)};
}

Camera Editor::camera() const { return {eye_, eye_ + cameraForward() * 10}; }

Vec3 Editor::boundsOf(size_t index) const {
    Level& level = *session_->level;
    Entity e = level.entities[index];
    // Things without a mesh are drawn as a marker.
    return level.registry.has<MeshRenderer>(e) ? level.registry.get<Transform>(e).scale : Vec3{0.5f, 0.5f, 0.5f};
}

Quat Editor::rotationOf(size_t index) const {
    Level& level = *session_->level;
    return level.registry.get<Transform>(level.entities[index]).rotation;
}

Vec3 Editor::reachOf(size_t index) const {
    const bool solid = session_->level->registry.has<MeshRenderer>(session_->level->entities[index]);
    const Vec3 half = solid ? boundsOf(index) * 0.5f : Vec3{};
    const Quat q = rotationOf(index);
    Vec3 reach;
    for (Vec3 axis : kAxes) {
        Vec3 side = rotate(q, {half.x * axis.x, half.y * axis.y, half.z * axis.z});
        reach += {std::fabs(side.x), std::fabs(side.y), std::fabs(side.z)};
    }
    return reach;
}

bool Editor::isSelected(size_t index) const {
    return session_->document.isSelected(session_->levelSource.owner[index]);
}

void Editor::frameSelection() {
    const Session& s = *session_;
    if (!s.level || s.level->entities.empty()) return;
    Vec3 low{1e30f, 1e30f, 1e30f}, high = -low;
    const bool all = s.document.selected().empty();
    for (size_t i = 0; i < s.level->entities.size(); ++i) {
        if (!all && !isSelected(i)) continue;
        const Vec3 p = s.levelSource.entities[i].position, reach = reachOf(i);
        for (int k = 0; k < 3; ++k) {
            low[k] = std::min(low[k], p[k] - reach[k]);
            high[k] = std::max(high[k], p[k] + reach[k]);
        }
    }
    if (low.x > high.x) return;  // it was only added just now
    float radius = std::max(length(high - low) * 0.5f, 1.5f);
    if (all) {
        yaw_ = 0.6f;
        pitch_ = -0.5f;
    }
    eye_ = (low + high) * 0.5f - cameraForward() * (radius * 1.7f);
}

int Editor::pick(Vec3 from, Vec3 direction) const {
    int best = -1;
    float nearest = 1e30f;
    const Expanded& source = session_->levelSource;
    for (size_t i = 0; i < source.entities.size(); ++i) {
        const Quat back = conjugate(rotationOf(i));  // the ray as the box sees it
        const Vec3 half = boundsOf(i) * 0.5f, start = rotate(back, from - source.entities[i].position);
        const Vec3 way = rotate(back, direction);
        float enter = 0, leave = 1e30f;
        for (int k = 0; k < 3; ++k) {  // slab test
            float inverse = 1 / (std::fabs(way[k]) < 1e-8f ? 1e-8f : way[k]);
            float a = (-half[k] - start[k]) * inverse, b = (half[k] - start[k]) * inverse;
            enter = std::max(enter, std::min(a, b));
            leave = std::min(leave, std::max(a, b));
        }
        if (enter <= leave && enter < nearest) {
            nearest = enter;
            best = source.owner[i];
        }
    }
    return best;
}

void Editor::flyCamera(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    bool hovered = ImGui::IsItemHovered();
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) flying_ = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) flying_ = false;
    Vec3 f = cameraForward(), right = normalize(cross(f, {0, 1, 0})), up = cross(right, f);
    if (flying_) {
        yaw_ -= io.MouseDelta.x * 0.005f;
        pitch_ = std::clamp(pitch_ - io.MouseDelta.y * 0.005f, -1.5f, 1.5f);
        auto axis = [](ImGuiKey plus, ImGuiKey minus) {
            return float(ImGui::IsKeyDown(plus)) - float(ImGui::IsKeyDown(minus));
        };
        Vec3 move = f * axis(ImGuiKey_W, ImGuiKey_S) + right * axis(ImGuiKey_D, ImGuiKey_A) +
                    Vec3{0, axis(ImGuiKey_E, ImGuiKey_Q), 0};
        eye_ += normalize(move) * (flySpeed_ * (io.KeyShift ? 3 : 1) * dt);
    }
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))
        eye_ += (up * io.MouseDelta.y - right * io.MouseDelta.x) * 0.02f;
    if (hovered && io.MouseWheel != 0) eye_ += f * (io.MouseWheel * 1.2f);
}

void Editor::drawLevel(int width, int height) {
    Renderer& r = app_.renderer();
    Session& s = *session_;
    r.beginFrame(width, height, camera(), true);
    s.level->moveParticles(std::min(ImGui::GetIO().DeltaTime, 0.1f));  // so emitters can be seen
    renderLevel(r, *s.level, 1);
    if (showGrid_) {
        // Follows the camera, so it seems endless.
        constexpr int kHalf = 40;
        float cx = std::round(eye_.x / 10) * 10, cz = std::round(eye_.z / 10) * 10;
        for (int i = -kHalf; i <= kHalf; ++i) {
            float x = cx + float(i), z = cz + float(i);
            auto strength = [](float v) { return std::fmod(std::fabs(v), 10.0f) < 0.5f ? 0.35f : 0.10f; };
            r.line({x, 0, cz - kHalf}, {x, 0, cz + kHalf}, {0.1f, 0.1f, 0.15f}, strength(x));
            r.line({cx - kHalf, 0, z}, {cx + kHalf, 0, z}, {0.1f, 0.1f, 0.15f}, strength(z));
        }
    }
    for (size_t i = 0; i < s.levelSource.entities.size(); ++i) {
        const EntityDesc& d = s.levelSource.entities[i];
        Entity e = s.level->entities[i];
        const bool selected = isSelected(i);
        const Quat q = rotationOf(i);
        if (!s.level->registry.has<MeshRenderer>(e)) {
            PointLight* light = s.level->registry.tryGet<PointLight>(e);
            Vec3 color = selected ? kSelected : light ? light->color : Vec3{0.95f, 0.9f, 0.5f};
            for (Vec3 axis : kAxes) r.line(d.position - axis * 0.3f, d.position + axis * 0.3f, color);
            r.boxLines(d.position, {0.3f, 0.3f, 0.3f}, color);
        }
        if (selected) {
            r.boxLines(d.position, boundsOf(i) * 1.01f + Vec3{0.03f, 0.03f, 0.03f}, kSelected, 1, q);
            if (d.kind == "camera") r.line(d.position, d.vec3("look", {}), kSelected, 0.6f);
        }
        if (d.has("to")) {
            Vec3 to = d.vec3("to", {});
            r.line(d.position, to, selected ? kSelected : Vec3{1, 1, 1}, 0.6f);
            r.boxLines(to, boundsOf(i), selected ? kSelected : Vec3{1, 1, 1}, 0.5f, q);
        }
        if (showColliders_)
            if (Collider* c = s.level->registry.tryGet<Collider>(e))
                r.boxLines(d.position, c->half * 2.02f, c->trigger ? Vec3{1, 0.9f, 0.2f} : Vec3{0.3f, 1, 0.4f}, 1, q);
    }
    r.endFrame();
}

void Editor::gizmo(ImVec2 origin, ImVec2 size, bool hovered) {
    Session& s = *session_;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const Camera cam = camera();
    const float aspect = size.x / size.y, tanY = std::tan(cam.fovY / 2);
    const Vec3 f = cameraForward(), right = normalize(cross(f, {0, 1, 0})), up = cross(right, f);
    auto toScreen = [&](Vec3 p) {
        Vec3 d = p - cam.position;
        float depth = std::max(dot(d, f), 0.01f);
        return ImVec2{origin.x + (dot(d, right) / (depth * tanY * aspect) + 1) * size.x / 2,
                      origin.y + (1 - dot(d, up) / (depth * tanY)) * size.y / 2};
    };
    const Vec3 ray = normalize(f + right * (((mouse.x - origin.x) / size.x * 2 - 1) * tanY * aspect) +
                               up * ((1 - (mouse.y - origin.y) / size.y * 2) * tanY));

    const EntityDesc* d = s.document.selection();  // null for many
    const bool many = s.document.selected().size() > 1;
    const Vec3 pivot = s.document.pivot();
    const Field* scaleField = nullptr;
    bool turns = many;
    if (const Kind* kind = d ? findKind(d->kind) : nullptr)
        for (const Field& field : kind->fields) {
            if (field.key == "size" || field.key == "radius") scaleField = &field;
            if (field.key == "rotation") turns = true;
        }
    const bool visible = (d || many) && dot(pivot - cam.position, f) > 0.2f &&
                         (tool_ == Tool::Move || (tool_ == Tool::Rotate ? turns : scaleField != nullptr));

    // A size belongs to the sides of the box, so that tool turns with it.
    Vec3 axes[3] = {kAxes[0], kAxes[1], kAxes[2]};
    if (tool_ == Tool::Scale && visible)
        for (Vec3& axis : axes) axis = rotate(fromDegrees(d->vec3("rotation", {})), axis);
    auto ring = [&](int axis, float radius, float angle) {
        return pivot + (kAxes[(axis + 1) % 3] * std::cos(angle) + kAxes[(axis + 2) % 3] * std::sin(angle)) * radius;
    };
    constexpr int kSegments = 48;
    constexpr float kStep = 2 * kPi / float(kSegments);
    float grabbed = 0;  // angle on the ring under the mouse

    int over = -1;
    if (visible) {
        const float reach = length(pivot - cam.position) * 0.16f;
        ImVec2 base = toScreen(pivot);
        if (hovered && dragAxis_ < 0 && tool_ == Tool::Rotate) {
            float best = 9;
            for (int i = 0; i < 3; ++i)
                for (int k = 0; k < kSegments; ++k) {
                    const ImVec2 a = toScreen(ring(i, reach, float(k) * kStep)), b = toScreen(ring(i, reach, float(k + 1) * kStep));
                    if (float dist = toSegment(mouse, a, b); dist < best) {
                        best = dist;
                        over = i;
                        grabbed = (float(k) + 0.5f) * kStep;
                    }
                }
        } else if (hovered && dragAxis_ < 0) {
            float best = 9;
            for (int i = 0; i < 3; ++i)
                if (float dist = toSegment(mouse, base, toScreen(pivot + axes[i] * reach)); dist < best) {
                    best = dist;
                    over = i;
                }
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
        for (int i = 0; i < 3; ++i) {
            const ImU32 colors[3] = {IM_COL32(235, 80, 75, 255), IM_COL32(115, 210, 90, 255), IM_COL32(80, 145, 250, 255)};
            ImU32 color = i == over || i == dragAxis_ ? IM_COL32(255, 225, 120, 255) : colors[i];
            if (tool_ == Tool::Rotate) {
                ImVec2 points[kSegments];
                for (int k = 0; k < kSegments; ++k) points[k] = toScreen(ring(i, reach, float(k) * kStep));
                draw->AddPolyline(points, kSegments, color, 3.0f, ImDrawFlags_Closed);
                continue;
            }
            ImVec2 tip = toScreen(pivot + axes[i] * reach);
            draw->AddLine(base, tip, color, 3);
            if (tool_ == Tool::Scale) {
                draw->AddRectFilled({tip.x - 6, tip.y - 6}, {tip.x + 6, tip.y + 6}, color);
            } else {
                float x = tip.x - base.x, y = tip.y - base.y, l = std::max(std::hypot(x, y), 1.0f);
                x /= l, y /= l;
                draw->AddTriangleFilled({tip.x + x * 12, tip.y + y * 12}, {tip.x - y * 6, tip.y + x * 6},
                                        {tip.x + y * 6, tip.y - x * 6}, color);
            }
        }
        draw->PopClipRect();
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const int hit = pick(cam.position, ray);
        const bool more = ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl;
        if (many && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && s.document.isSelected(hit)) {
            s.document.select({hit});  // only this one out of its group
            scrollTree_ = true;
        } else if (over >= 0) {
            dragAxis_ = over;
            dragOriginals_ = s.document.selectedEntities();
            dragPivot_ = pivot;
            if (tool_ == Tool::Rotate) {
                // Pulling along the ring turns it, also when it is seen from the side.
                const float radius = length(pivot - cam.position) * 0.16f;
                const ImVec2 a = toScreen(ring(over, radius, grabbed - 0.05f)), b = toScreen(ring(over, radius, grabbed + 0.05f));
                dragMouse_ = {mouse.x, mouse.y, 0};
                dragTangent_ = Vec3{b.x - a.x, b.y - a.y, 0} * 10;
            } else {
                dragStart_ = alongAxis(pivot, axes[over], cam.position, ray);
            }
            s.document.beginEdit();
        } else {
            if (!more) s.document.select(s.document.groupOf(hit));
            else if (hit >= 0) s.document.toggle(s.document.groupOf(hit));
            scrollTree_ = true;
        }
        return;
    }
    if (dragAxis_ < 0) return;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || dragOriginals_.size() != s.document.selected().size()) {
        dragAxis_ = -1;
        s.document.endEdit();
        return;
    }
    const int k = dragAxis_;
    const bool snapping = snap_ && !ImGui::GetIO().KeyCtrl;
    const float moved = alongAxis(dragPivot_, axes[k], cam.position, ray) - dragStart_;
    auto snapped = [&](float v) { return snapping ? std::round(v * 2) / 2 : v; };
    Document::Entities next = dragOriginals_;
    if (tool_ == Tool::Rotate) {
        const float pull = std::max(dot(dragTangent_, dragTangent_), 25.0f);
        float degrees = dot(Vec3{mouse.x, mouse.y, 0} - dragMouse_, dragTangent_) / pull * 180 / kPi;
        if (snapping) degrees = std::round(degrees / 15) * 15;
        const Quat turn = Quat::axisAngle(kAxes[k], radians(degrees));
        if (degrees != 0)
            for (EntityDesc& e : next) {
                if (many) {  // around the middle of all
                    const bool had = e.has("rotation");
                    place(e, dragPivot_ - rotate(turn, dragPivot_), turn);
                    const Kind* kind = findKind(e.kind);
                    const bool can = kind && std::any_of(kind->fields.begin(), kind->fields.end(),
                                                         [](const Field& field) { return field.key == "rotation"; });
                    if (!can && !had) e.erase("rotation");  // a ball looks the same
                } else {
                    e.set("rotation", formatVec3(toDegrees(turn * fromDegrees(e.vec3("rotation", {})))));
                }
                if (e.has("rotation")) e.set("rotation", formatVec3(tidy(e.vec3("rotation", {}))));
            }
    } else if (tool_ == Tool::Move) {
        // In steps from where it was, so things off the grid stay aligned.
        const float by = snapped(moved);
        for (EntityDesc& e : next) {
            e.position[k] += by;
            for (const char* key : {"to", "look"}) {
                if (!e.has(key) || (key[0] == 'l' && !many)) continue;  // a camera on its own keeps its target
                Vec3 to = e.vec3(key, {});
                to[k] += by;
                e.set(key, formatVec3(to));
            }
        }
    } else if (scaleField && !many) {
        EntityDesc original = dragOriginals_[0];
        if (!original.has(scaleField->key)) original.set(scaleField->key, scaleField->fallback);
        if (scaleField->key == "radius") {
            next[0].set("radius", formatNumber(std::max(original.number("radius", 0.5f) + snapped(moved), 0.1f)));
        } else {
            Vec3 v = original.vec3("size", {1, 1, 1});
            v[k] = std::max(v[k] + snapped(moved * 2), 0.1f);
            next[0].set("size", formatVec3(v));
        }
    }
    if (next != s.document.selectedEntities()) s.document.editAll(next);
}

void Editor::toolbar() {
    Session& s = *session_;
    auto toggle = [](const char* label, bool on) {
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, {0.78f, 0.34f, 0.11f, 1});
        bool clicked = ImGui::Button(label);
        if (on) ImGui::PopStyleColor();
        return clicked;
    };
    if (s.stage) {
        if (toggle("Stop", true)) return stop();
        ImGui::SetItemTooltip("F5");
        ImGui::SameLine();
        if (toggle(paused_ ? "Resume" : "Pause", paused_)) {
            paused_ = !paused_;
            setEngaged(false);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!paused_);
        if (ImGui::Button("Step")) attempt([&] { s.stage->singleStep(); });
        ImGui::SetItemTooltip("one physics step, 1/120 s");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(engaged_ ? "escape gives the mouse back" : "click the view to control the game");
        return;
    }
    if (s.inPrefab) {
        if (toggle(("< Back to " + s.backTo).c_str(), true)) return leavePrefab();
        ImGui::SetItemTooltip("what you change here changes every copy of this prefab");
    } else if (toggle("Play", true)) {
        return play(false);
    }
    if (!s.inPrefab) ImGui::SetItemTooltip("F5");
    if (s.type->id() == "marble" && !s.inPrefab) {
        ImGui::SameLine();
        if (ImGui::Button("Watch bot")) return play(true);
        ImGui::SetItemTooltip("follows the waypoints");
    }
    ImGui::SameLine(0, 24);
    if (toggle("Move", tool_ == Tool::Move)) tool_ = Tool::Move;
    ImGui::SetItemTooltip("W");
    ImGui::SameLine();
    if (toggle("Rotate", tool_ == Tool::Rotate)) tool_ = Tool::Rotate;
    ImGui::SetItemTooltip("E");
    ImGui::SameLine();
    if (toggle("Scale", tool_ == Tool::Scale)) tool_ = Tool::Scale;
    ImGui::SetItemTooltip("R");
    ImGui::SameLine(0, 24);
    ImGui::Checkbox("Snap", &snap_);
    ImGui::SetItemTooltip("steps of half a unit or 15 degrees, hold ctrl to turn it off for a moment");
    ImGui::SameLine();
    ImGui::Checkbox("Colliders", &showColliders_);
}

void Editor::viewport(float dt) {
    Session& s = *session_;
    const bool open = ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (open && !s.scene.empty()) toolbar();
    ImVec2 size = ImGui::GetContentRegionAvail();
    const bool visible = open && !s.scene.empty() && size.x > 8 && size.y > 8;

    if (s.stage) {
        Stage& stage = *s.stage;
        stage.fps = app_.fps();
        bool ok = attempt([&] {
            if (paused_) stage.input.beginFrame();
            else stage.advance(dt);
        });
        if (!ok || stage.finished()) stop();
        else app_.captureMouse(engaged_ && stage.wantsMouse());
    }
    if (visible) {
        const ImVec2 pixels = ImGui::GetIO().DisplayFramebufferScale;
        const int w = int(size.x * pixels.x), h = int(size.y * pixels.y);
        if (s.stage) s.stage->render(w, h, true);
        else drawLevel(w, h);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::Image(ImTextureID(app_.renderer().viewportTexture()), size, {0, 1}, {1, 0});
        // A button on top takes the clicks, or dragging would move the window.
        ImGui::SetCursorScreenPos(origin);
        ImGui::InvisibleButton("view", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                                                 ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();
        if (s.stage) {
            if (hovered && !paused_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) setEngaged(true);
        } else {
            flyCamera(dt);
            if (!flying_) gizmo(origin, size, hovered);
        }
        FrameStats stats = app_.renderer().stats();
        char text[96];
        SDL_snprintf(text, sizeof text, "%.0f fps   %d objects   %d draw calls", double(app_.fps()), stats.instances,
                     stats.drawCalls);
        if (!s.stage)
            ImGui::GetWindowDrawList()->AddText({origin.x + 10, origin.y + size.y - ImGui::GetFontSize() - 8},
                                                IM_COL32(255, 255, 255, 190), text);
    }
    ImGui::End();
}
