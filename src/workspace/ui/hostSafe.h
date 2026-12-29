#pragma once
#include <QWidget>
#include <utility>

namespace smartflow
{
/// @brief A control whose announcement can lead a host to delete the workspace or to open another document.
// Qt goes on using many controls after they have announced a change. When its panel is deleted during the
// announcement, such a control therefore stays until Qt has returned to the event loop.
class HostSafeControl
{
  public:
    // Call this before the parent of such controls is deleted, also with deleteLater(): the host can run an event
    // loop of its own, which deletes the parent before the announcement is over.
    static void silenceAll(const QWidget& parent)
    {
        for (QWidget* widget : parent.findChildren<QWidget*>())
            if (auto* control{dynamic_cast<HostSafeControl*>(widget)})
                control->silence();
    }

  protected:
    ~HostSafeControl() = default;

  private:
    virtual void silence() = 0;
};

template <class Control> class HostSafe final : public Control, public HostSafeControl
{
  public:
    using Control::Control;

    template <typename Signal, typename Answer> void onChange(Signal signal, const QObject& context, Answer answer)
    {
        QObject::connect(this, signal, &context,
                         [this, answer = std::move(answer)](auto... values)
                         {
                             ++answering;
                             answer(values...);
                             --answering;
                             // Not before: the host can run an event loop of its own while it answers.
                             if (orphaned && !answering)
                                 this->deleteLater();
                         });
    }

  private:
    void silence() override
    {
        this->blockSignals(true);
        orphaned = answering > 0;
        if (orphaned)
            this->setParent(nullptr);
    }

    int answering{0};
    bool orphaned{false};
};
} // namespace smartflow
