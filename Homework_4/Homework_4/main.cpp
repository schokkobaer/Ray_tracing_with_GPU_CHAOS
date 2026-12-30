#include "Renderer.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QWidget>

#include <cstdint>
#include <utility>

class Viewport : public QWidget
{
public:
	using QWidget::QWidget;

	void SetFrame(QImage frame)
	{
		image = std::move(frame);
		update();
	}

	const QImage& Frame() const { return image; }

protected:
	void paintEvent(QPaintEvent*) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), Qt::black);
		if (!image.isNull())
		{
			QSize size = image.size();
			size.scale(this->size(), Qt::KeepAspectRatio);
			const QRect target(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size);
			painter.drawImage(target, image);
		}
	}

private:
	QImage image;
};

class MainWindow : public QMainWindow
{
public:
	MainWindow()
	{
		setWindowTitle(QStringLiteral("Direct3D 12 Viewport"));
		resize(800, 650);
		viewport = new Viewport(this);
		setCentralWidget(viewport);
		fpsLabel = new QLabel(QStringLiteral("FPS: 0.0"), this);
		statusBar()->addPermanentWidget(fpsLabel);

		QAction* save = menuBar()->addMenu(QStringLiteral("File"))->addAction(QStringLiteral("Save current frame..."));
		connect(save, &QAction::triggered, this, [this]() {
			if (viewport->Frame().isNull())
			{
				QMessageBox::warning(this, QStringLiteral("Save frame"), QStringLiteral("No frame is available yet."));
				return;
			}
			const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save frame"),
				QStringLiteral("frame.bmp"), QStringLiteral("Bitmap image (*.bmp)"));
			if (!path.isEmpty() && !viewport->Frame().save(path, "BMP"))
			{
				QMessageBox::critical(this, QStringLiteral("Save failed"), QStringLiteral("Could not save the image."));
			}
		});

		connect(&frameTimer, &QTimer::timeout, this, [this]() {
			QImage frame;
			if (!renderer.RenderFrame(frameIndex, frame))
			{
				frameTimer.stop();
				fpsTimer.stop();
				QMessageBox::critical(this, QStringLiteral("Rendering failed"),
					QStringLiteral("Could not render the frame. See the console for details."));
				return;
			}
			++frameIndex;
			++framesSinceUpdate;
			viewport->SetFrame(std::move(frame));
		});
		connect(&fpsTimer, &QTimer::timeout, this, [this]() {
			const qint64 elapsed = fpsClock.restart();
			if (elapsed > 0)
			{
				fpsLabel->setText(QStringLiteral("FPS: %1").arg(framesSinceUpdate * 1000.0 / elapsed, 0, 'f', 1));
				framesSinceUpdate = 0;
			}
		});
	}

	bool Start()
	{
		if (!renderer.Initialize())
		{
			return false;
		}
		fpsClock.start();
		fpsTimer.start(1000);
		frameTimer.setTimerType(Qt::PreciseTimer);
		frameTimer.start(16);
		return true;
	}

private:
	Renderer renderer;
	Viewport* viewport = nullptr;
	QLabel* fpsLabel = nullptr;
	QTimer frameTimer;
	QTimer fpsTimer;
	QElapsedTimer fpsClock;
	std::uint64_t frameIndex = 0;
	std::uint64_t framesSinceUpdate = 0;
};

int main(int argc, char* argv[])
{
	QApplication application(argc, argv);
	MainWindow window;
	if (!window.Start())
	{
		QMessageBox::warning(nullptr, QStringLiteral("Renderer not started"),
			QStringLiteral("GPU selection was cancelled or Direct3D initialization failed. See the console for details."));
		return 1;
	}
	window.show();
	return application.exec();
}
