# Include after the project Makefile to pick up all renderer changes.
$(BUILD)/host-flight: $(BUILD)/research/host/flight.o $(HOST) $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkQueueSubmit2 -Wl,--wrap=vkQueuePresentKHR $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/host/flight.d

# Optional Wayland diagnostics. Needs wayland-scanner and the presentation protocol XML.
PRESENT_XML := /usr/share/wayland-protocols/stable/presentation-time/presentation-time.xml
HOST_RESEARCH := $(BUILD)/research/host
$(HOST_RESEARCH)/presentation-client.h: $(PRESENT_XML)
	@mkdir -p $(@D)
	wayland-scanner client-header $< $@
$(HOST_RESEARCH)/presentation-protocol.o: $(PRESENT_XML)
	@mkdir -p $(@D)
	wayland-scanner private-code $< $(@:.o=.c)
	$(CC) -O2 -c $(@:.o=.c) -o $@
$(HOST_RESEARCH)/feedback.o: research/host/flight.cpp research/host/feedback.hpp $(HOST_RESEARCH)/presentation-client.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DFLY_FEEDBACK -isystem $(HOST_RESEARCH) -MMD -MP -c $< -o $@
$(BUILD)/host-feedback: $(HOST_RESEARCH)/feedback.o $(HOST_RESEARCH)/presentation-protocol.o $(HOST) $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkQueueSubmit2 -Wl,--wrap=vkQueuePresentKHR $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -lwayland-client -o $@
-include $(HOST_RESEARCH)/feedback.d

# Reduce the capabilities observed by the window selection path, without changing the driver.
$(BUILD)/host-limits: $(HOST_RESEARCH)/limits.o $(HOST) $(BUILD)/engine/gpu.o $(BUILD)/engine/frames.o
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkGetPhysicalDeviceProperties -Wl,--wrap=vkGetPhysicalDeviceFormatProperties $^ $(LDLIBS) $(SDL_LIBS) -o $@
-include $(HOST_RESEARCH)/limits.d

# Optional X11 Present extension event correlation.
$(HOST_RESEARCH)/xpresent.o: research/host/flight.cpp research/host/xpresent.hpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(XPRESENT_CPPFLAGS) -DFLY_FEEDBACK -DFLY_XPRESENT -MMD -MP -c $< -o $@
$(BUILD)/host-xfeedback: $(HOST_RESEARCH)/xpresent.o $(HOST) $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkQueueSubmit2 -Wl,--wrap=vkQueuePresentKHR $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -lX11 -l:libXpresent.so.1 -o $@
-include $(HOST_RESEARCH)/xpresent.d
