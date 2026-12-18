#include <lv2/core/lv2.h>

#include <lv2/urid/urid.h>
#include <lv2/patch/patch.h>
#include <lv2/atom/util.h>
#include <cstring>
struct Instance { float* data[3]{}; LV2_URID val, obj, set, number; int gain=0; };
static LV2_Handle make(const LV2_Descriptor*, double, const char*, const LV2_Feature* const* features) {
  while (*features) {
    auto f = *features++;
    if (std::strcmp(f->URI,LV2_URID__map) != 0) continue;
    auto* m=static_cast<LV2_URID_Map*>(f->data);
    auto id=[&](auto uri){return m->map(m->handle,uri);};
    return new Instance{{},id(LV2_PATCH__value),id(LV2_ATOM__Object),id(LV2_PATCH__Set),id(LV2_ATOM__Int)};
  }
  return nullptr;
}
static void port(LV2_Handle handle, uint32_t index, void* data) {
  if (index < 3) static_cast<Instance*>(handle)->data[index] = static_cast<float*>(data);
}
static void render(LV2_Handle handle, uint32_t frames) {
  auto data = static_cast<Instance*>(handle)->data;
  auto& s=*static_cast<Instance*>(handle);
  auto* seq=reinterpret_cast<LV2_Atom_Sequence*>(data[2]);
  LV2_ATOM_SEQUENCE_FOREACH(seq, ev) {
    if (ev->body.type!=s.obj) continue;
    auto* ob=reinterpret_cast<LV2_Atom_Object*>(&ev->body);
    if(ob->body.otype!=s.set)continue;
    const LV2_Atom* value=nullptr;
    lv2_atom_object_get(ob,s.val,&value,0);
    if(value && value->type==s.number)s.gain=reinterpret_cast<const LV2_Atom_Int*>(value)->body;
  }
  const auto gain = s.gain;
  for (uint32_t i = 0; i < frames; ++i) data[1][i] = gain * data[0][i];
}
static void destroy(LV2_Handle handle) { delete static_cast<Instance*>(handle); }
static const LV2_Descriptor fx{"urn:tone3000:test:intpatch20", make, port, nullptr, render, nullptr, destroy, nullptr};
LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index) { return index ? nullptr : &fx; }
