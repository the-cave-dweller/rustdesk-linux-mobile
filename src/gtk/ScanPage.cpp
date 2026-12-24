// The camera, looking for the QR code of a server.
#include "Scanner.h"
#include "Ui.h"

namespace gtk {
namespace {
class ScanPage : public Page, public core::Scanner::View {
 public:
  explicit ScanPage(Window &w) : window_(w), scanner_(*this) {
    GtkWidget *bars = adw_toolbar_view_new(), *header = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), header);
    flip_ = iconButton("flip", tr("Switch camera"), [this] { scanner_.flip(); });
    light_ = iconButton("flash", tr("Flashlight"), [this] { scanner_.setLight(!scanner_.light()); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), flip_);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), light_);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), iconButton("image", tr("Choose a picture"), [this] { scanner_.pickImage(); }));

    GtkWidget *over = gtk_overlay_new();
    css(over, "rd-scan");
    gtk_widget_set_overflow(over, GTK_OVERFLOW_HIDDEN);
    picture_ = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(picture_), GTK_CONTENT_FIT_COVER);
    gtk_widget_set_vexpand(picture_, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(over), picture_);
    frame_ = box(GTK_ORIENTATION_VERTICAL);
    css(frame_, "rd-scan-frame");
    gtk_widget_set_size_request(frame_, 220, 220);
    gtk_widget_set_halign(frame_, GTK_ALIGN_CENTER), gtk_widget_set_valign(frame_, GTK_ALIGN_CENTER);
    gtk_widget_set_can_target(frame_, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(over), frame_);

    // What there is instead of the picture.
    empty_ = box(GTK_ORIENTATION_VERTICAL, 18);
    css(empty_, "rd-empty");
    gtk_widget_set_valign(empty_, GTK_ALIGN_CENTER);
    add(empty_, icon("camera", 56));
    message_ = label("", nullptr, true);
    gtk_label_set_justify(GTK_LABEL(message_), GTK_JUSTIFY_CENTER), gtk_label_set_xalign(GTK_LABEL(message_), 0.5);
    add(empty_, message_);
    GtkWidget *pick = gtk_button_new_with_label(tr("Choose a picture").c_str());
    css(pick, "pill"), css(pick, "suggested-action");
    gtk_widget_set_halign(pick, GTK_ALIGN_CENTER);
    on(pick, "clicked", [this] { scanner_.pickImage(); });
    add(empty_, pick);
    gtk_overlay_add_overlay(GTK_OVERLAY(over), empty_);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), over);
    page = adw_navigation_page_new(bars, tr("Scan QR").c_str());
    changed();
    core::post(alive_.guard([this] { scanner_.start(); }));
  }

  void picture(const uint8_t *rgba, int width, int height) override {
    GBytes *b = g_bytes_new(rgba, size_t(width) * height * 4);
    GdkTexture *t = gdk_memory_texture_new(width, height, GDK_MEMORY_R8G8B8X8, b, size_t(width) * 4);
    g_bytes_unref(b);
    gtk_picture_set_paintable(GTK_PICTURE(picture_), GDK_PAINTABLE(t));
    g_object_unref(t);
  }
  void changed() override {
    const bool seeing = scanner_.seeing();
    gtk_widget_set_visible(frame_, seeing), gtk_widget_set_visible(empty_, !seeing);
    if (!seeing) gtk_picture_set_paintable(GTK_PICTURE(picture_), nullptr);
    gtk_label_set_text(GTK_LABEL(message_), scanner_.message.c_str());
    gtk_widget_set_visible(flip_, scanner_.canFlip()), gtk_widget_set_visible(light_, scanner_.canLight());
    gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_child(GTK_BUTTON(light_))), iconName(scanner_.light() ? "flash_off" : "flash").c_str());
  }
  void finished() override { window_.pop(); }

 private:
  Window &window_;
  core::Scanner scanner_;
  GtkWidget *picture_, *frame_, *empty_, *message_, *flip_, *light_;
  core::Alive alive_;
};
}  // namespace

std::unique_ptr<Page> scanPage(Window &w) { return std::make_unique<ScanPage>(w); }
}  // namespace gtk
