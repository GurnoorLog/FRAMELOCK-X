# Workbench design

The default route is the full-screen Rerun WebViewer. Its blueprint, spatial view, plots, selection, timeline, and panel arrangement use Rerun 0.44.0. The only app control outside the viewer is the FRAMELOCK-X launcher and its dialog. The notes below describe the retained `/legacy/` dashboard.

Use blue-black canvases, graphite panels, and narrow toolbars. The top bar groups the QNX connection, data mode, and scenario controls. A slim navigation rail gives the spatial viewport room and keeps recording actions available across views.

Use cyan for navigation and timeline focus, green for verified observations and committed motion, amber for holds, and lilac for optical data, replay, and an unknown reply. State always has a text label. System sans labels controls and monospace aligns measurements and timestamps.

The spatial viewport uses metre rulers, major and minor gridlines, and compact event labels. Observation layers and witness overlays have separate controls. The time ruler and residual, motion, and state tracks share one cursor with the map and inspector. The decision and authoritative pose stay visible at the top of the inspector. Inputs, residuals, and motion authorization can collapse independently. Recovery and witness sections appear when there is relevant evidence.

On narrow screens, the rail becomes a horizontal toolbar and the inspector stacks under the map. Keep the timeline legend available at all supported widths.
