#include "Values.h"

QVariantMap values(const core::MenuItem &i) {
  return {{"label", q(i.label)}, {"icon", q(i.icon)}, {"enabled", i.enabled}, {"separator", i.separator},
          {"checkable", i.checkable}, {"checked", i.checked}, {"destructive", i.destructive}};
}

QVariantMap values(const core::Item &i) {
  static const char *kinds[] = {"text", "entry", "check", "radio", "slider", "separator", "code", "link", "tiles", "chips", "colours", "keys"};
  QVariantList choices;
  for (const core::Choice &c : i.choices) choices.append(QVariantMap{{"value", q(c.value)}, {"label", q(c.label)}, {"enabled", c.enabled}, {"colour", q(c.colour)}});
  return {{"icon", q(i.icon)}, {"short", i.short_}, {"kind", kinds[i.kind]}, {"key", q(i.key)}, {"label", q(i.label)}, {"value", q(i.value)}, {"choices", choices},
          {"enabled", i.enabled}, {"secret", i.secret}, {"digits", i.digits}, {"multiline", i.multiline}, {"quiet", i.quiet},
          {"hint", q(i.hint)}, {"from", i.from}, {"to", i.to}, {"step", i.step}, {"unit", q(i.unit)}, {"onlyWhen", q(i.only_when)}};
}

QVariantMap values(const core::Dialog &d) {
  QVariantList items, buttons;
  for (const auto &i : d.items) items.append(values(i));
  static const char *styles[] = {"plain", "suggested", "destructive"};
  for (const auto &b : d.buttons) buttons.append(QVariantMap{{"id", q(b.id)}, {"label", q(b.label)}, {"style", styles[b.style]}});
  return {{"tag", q(d.tag)}, {"icon", q(d.icon)}, {"title", q(d.title)}, {"text", q(d.text)}, {"items", items}, {"buttons", buttons},
          {"submit", q(d.submit)}, {"cancel", q(d.cancel)}, {"counting", q(d.counting)}, {"seconds", d.seconds}, {"locked", d.locked},
          {"waitButtons", d.wait_buttons}};
}

QVariantMap values(const core::Row &r) {
  return {{"isSwitch", r.kind == core::Row::Switch}, {"icon", q(r.icon)}, {"title", q(r.title)}, {"subtitle", q(r.subtitle)},
          {"value", q(r.value)}, {"on", r.on}, {"enabled", r.enabled}, {"arrow", r.arrow}, {"warning", r.warning},
          {"runs", bool(r.run)}, {"edits", bool(r.edit)}};
}

QVariantList values(const std::vector<core::Section> &sections) {
  QVariantList all;
  for (const auto &x : sections) {
    QVariantList rows;
    for (const auto &r : x.rows) rows.append(values(r));
    all.append(QVariantMap{{"title", q(x.title)}, {"rows", rows}});
  }
  return all;
}

QVariantList keys(const std::vector<core::KeyCap> &caps) {
  QVariantList all;
  for (const auto &k : caps)
    all.append(QVariantMap{{"text", q(k.text)}, {"icon", q(k.icon)}, {"key", q(k.key)}, {"line", k.line}, {"combined", k.combined}, {"writes", k.writes}});
  return all;
}

core::json fromValues(const QVariantMap &m) {
  core::json j = core::json::object();
  for (auto i = m.begin(); i != m.end(); ++i) j[s(i.key())] = s(i.value().toString());
  return j;
}
