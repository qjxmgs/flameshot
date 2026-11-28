// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "modificationcommand.h"
#include "capturewidget.h"

ModificationCommand::ModificationCommand(
  CaptureWidget* captureWidget,
  const CaptureToolObjects& captureToolObjects,
  const CaptureToolObjects& captureToolObjectsBackup)
  : m_captureWidget(captureWidget)
{
    m_captureToolObjects = captureToolObjects;
    m_captureToolObjectsBackup = captureToolObjectsBackup;
}

void ModificationCommand::undo()
{
    m_captureWidget->setCaptureToolObjects(m_captureToolObjectsBackup);
}

void ModificationCommand::redo()
{
    m_captureWidget->setCaptureToolObjects(m_captureToolObjects);
}

LayerOrderCommand::LayerOrderCommand(CaptureWidget* captureWidget,
                                     int source,
                                     int destination,
                                     bool exchange)
  : m_captureWidget(captureWidget)
  , m_source(source)
  , m_destination(destination)
  , m_exchange(exchange)
{}

void LayerOrderCommand::undo()
{
    m_captureWidget->applyLayerOrder(m_destination, m_source, m_exchange);
}

void LayerOrderCommand::redo()
{
    m_captureWidget->applyLayerOrder(m_source, m_destination, m_exchange);
}
