<!-- Kept as Jesse wrote it (2026-12-12). Exploratory, not final: squared's
GUI guidelines (../../guidelines/gui.md) take from it what fits squared and
its priorities. Change the guidelines, not this file, as decisions are made. -->

# Motif-Inspired Mobile GUI: Design Principles and Research Direction

**Project:** Squared SDK / sqIDE\
**Document type:** Design research\
**Status:** Exploratory guidance for a pre-alpha implementation\
**Scope:** Visual language, interaction principles, and reusable GUI
component contracts

------------------------------------------------------------------------

## 1. Purpose and context

sqIDE is a real application built with the Squared SDK. The
workspace-manager screenshot discussed during this research is a working
application screen, not a static mockup. The application and its GUI are
still in the implementation phase and should be understood as
**pre-alpha**.

The purpose of this document is not to diagnose the existing screen as
broken or prescribe a wholesale redesign. The existing implementation is
a useful baseline and demonstrates that the GUI is already operational.
This document captures a design direction worth investigating as sqIDE
and the wider Squared GUI system mature.

The proposed direction is a **Motif-inspired mobile interface**: retain
the clarity, explicitness, and structured interaction style associated
with classic Motif-era desktop interfaces, while accommodating
touch-first devices and preserving support for keyboard and pointer
input where available.

The objective is not to reproduce a 1990s desktop pixel-for-pixel. It is
to carry forward useful interaction principles in a contemporary,
multi-input environment.

## 2. Design philosophy

The central proposition is:

> The interface should make its structure, available operations, and
> current state understandable without requiring the user to guess.

This can be translated into seven principles:

1.  Strong visual structure.
2.  Explicit controls.
3.  Predictable behavior.
4.  Input independence: keyboard, pointer, and touch.
5.  Adaptive information density.
6.  Purposeful motion.
7.  Consistent component behavior.

A further principle---user control---supports and constrains all seven.

These principles are intended to guide design decisions and SDK
component contracts. They are not claims that the current sqIDE
implementation fails to meet them.

------------------------------------------------------------------------

## 3. Strong visual structure

### Definition

The visual presentation communicates the organization and hierarchy of
information before the user reads every detail.

Visual structure is the spatial and visual organization of an interface:
grouping, hierarchy, alignment, spacing, borders, typography, and
surface treatment.

### Implications

-   Related information should be visually grouped.
-   Distinct information types should have distinguishable treatments.
-   Controls should be visually distinguishable from static information.
-   Containers should communicate grouping and ownership.
-   Hierarchy should be conveyed through more than color alone.
-   Spacing, alignment, borders, and typography should be systematic
    rather than arbitrary.
-   Surface treatments should have consistent meanings.

### Motif-inspired interpretation

A restrained palette, rectangular geometry, clear borders, and
deliberate raised or recessed surfaces can support this principle.
Bevels should communicate the relationship between surfaces and
controls, not become decoration for its own sake.

A Motif-inspired skin might define a small set of surface roles:

-   Base/background surface.
-   Raised control surface.
-   Recessed content surface.
-   Selected or active surface.
-   Disabled surface.
-   Focus indication.
-   Separator.

The exact palette and bevel treatment remain implementation decisions to
be tested against real devices and display conditions.

### Design questions

-   Can users recognize the screen's major regions at a glance?
-   Is the selected item visually distinguishable from unselected items?
-   Can users distinguish an action from a label or value?
-   Does each border, inset, or raised surface have a consistent
    purpose?

------------------------------------------------------------------------

## 4. Explicit controls

### Definition

Available operations should be identifiable and understandable.
Essential functionality should not depend on users discovering
undocumented gestures or guessing what an icon means.

This principle concerns discoverability and affordance.

### Implications

-   Actions should have identifiable controls.
-   Controls should communicate their purpose through labels, familiar
    conventions, or both.
-   Important operations should not exist exclusively behind hidden
    gestures.
-   Context menus remain useful, but should supplement rather than
    conceal essential actions.
-   Disabled controls should communicate that they are unavailable.
-   Activation should produce appropriate feedback.
-   Destructive operations should be distinguishable from ordinary
    actions.

Explicit controls do not require every possible operation to remain
permanently visible. The goal is to make important functionality
discoverable without turning every screen into a wall of buttons.

### Design questions

-   Can users identify the available operations without experimenting?
-   Are icon-only actions sufficiently familiar or clearly explained?
-   Are destructive actions distinguishable?
-   Does the interface expose essential operations without requiring a
    long-press or swipe?

------------------------------------------------------------------------

## 5. Predictable behavior

### Definition

The same operation should produce the same kind of result under the same
conditions.

Predictability reduces the amount of behavior users must memorize. It is
especially important when the same application can be operated through
different input methods.

### Implications

-   Selection should work consistently across comparable lists.
-   Dialogs should follow consistent confirmation and cancellation
    conventions.
-   Cancel should not unexpectedly commit an operation.
-   Back navigation should have a defined and consistent meaning.
-   Focus movement should follow established rules.
-   Errors should not silently mutate application state.
-   Equivalent actions should have equivalent results regardless of
    whether they are activated by touch, pointer, or keyboard.

### Example: deleting a workspace

A conventional deletion flow could be:

1.  The user activates Delete.
2.  The application presents a confirmation.
3.  The user confirms or cancels.
4.  Confirmation performs the deletion.
5.  Cancellation leaves the workspace unchanged.

The exact flow may vary where undo, trash, or other recovery mechanisms
exist. What matters is that the semantics are deliberate and consistent.

### Design questions

-   Can users anticipate what an operation will do?
-   Does cancellation reliably leave state unchanged?
-   Do equivalent controls behave equivalently across screens?
-   Are state transitions and error conditions explicit?

------------------------------------------------------------------------

## 6. Input independence: keyboard, pointer, and touch

### Definition

The interface should support the input methods available on a device
without treating any applicable method as an incomplete afterthought.

This is especially relevant to a development environment. sqIDE is
mobile-focused, but physical keyboards and pointing devices are valuable
when available.

### Keyboard

Potential conventions include:

-   Tab and Shift+Tab for focus traversal.
-   Enter and Space for activation where appropriate.
-   Escape for cancellation or dismissal.
-   Arrow keys for list and menu navigation.
-   Standard text-editing and clipboard shortcuts.
-   Visible keyboard focus.
-   Shortcuts for frequent operations where they can be applied
    consistently.

These are conventions to adopt deliberately, not a requirement to bind
every key on every screen.

### Pointer

Potential support includes:

-   Click to activate or select.
-   Double-click where it has a clear, consistent meaning.
-   Contextual actions through right-click.
-   Hover feedback where useful.
-   Scroll-wheel support.
-   Dragging only where the operation and its result are clear.

### Touch

Touch support should include:

-   Adequate hit areas.
-   Clear pressed feedback.
-   Natural scrolling.
-   No essential hover-only functionality.
-   No essential right-click-only functionality.
-   Gestures that supplement, rather than obscure, the primary
    interaction model.

### Shared command model

Different input methods should converge on the same application
operation. For example, a keyboard activation, pointer click, and touch
tap on an Open control should all invoke the same workspace-opening
behavior.

This suggests separating:

-   Input event interpretation.
-   Component interaction behavior.
-   Application commands and state changes.

The application operation should not need to know which physical input
method initiated it.

### Design questions

-   Can the same operation be completed through each applicable input
    method?
-   Is focus visible when using a keyboard?
-   Can touch users access functionality otherwise exposed through
    pointer-specific interactions?
-   Do input methods invoke the same underlying operation rather than
    duplicate business logic?

------------------------------------------------------------------------

## 7. Adaptive information density

### Definition

The interface should accommodate touch interaction without unnecessarily
reducing the amount of useful information visible on screen.

This is a balance between the compactness traditionally associated with
desktop interfaces and the larger interaction targets needed for touch.

### Implications

-   Do not enlarge every visual element merely because the device is
    mobile.
-   Separate visual dimensions from interactive hit areas where
    practical.
-   Preserve compact metadata and useful list density.
-   Avoid excessive padding and oversized cards.
-   Prefer scrolling over unnecessarily tall content blocks.
-   Use expandable details when secondary information does not need to
    remain permanently visible.
-   Keep frequent actions accessible.
-   Adapt layout to available space rather than assuming one screen
    geometry.

### Visual size versus interaction size

These are related but distinct properties:

  -----------------------------------------------------------------------
  Property                            Meaning
  ----------------------------------- -----------------------------------
  Visual size                         The space an element occupies in
                                      the layout

  Interaction size                    The region in which an input
                                      activates the element
  -----------------------------------------------------------------------

A compact visual row may have a larger interaction region, provided hit
regions do not overlap or make targeting ambiguous. The appropriate
dimensions should be tested on actual devices and with the supported
input methods.

### Design questions

-   How much useful information is visible without scrolling?
-   Can users comfortably activate controls with a finger?
-   Is padding serving a real grouping or interaction purpose?
-   Does a layout adapt to landscape, portrait, and larger displays
    without losing its hierarchy?

------------------------------------------------------------------------

## 8. Purposeful motion

### Definition

Animation should communicate meaningful changes in state or spatial
relationships, rather than exist merely to decorate the interface.

The intended character is restrained and responsive. A Motif-inspired
interface can feel immediate and transactional without being visually
inert.

### Potentially useful motion

-   Expanding or collapsing a panel.
-   Showing or dismissing a dialog.
-   Communicating a selection or navigation transition.
-   Indicating progress or ongoing work.
-   Explaining a change in spatial relationship.

### Motion to avoid by default

-   Continuously animated backgrounds.
-   Decorative bouncing or pulsing controls.
-   Elaborate transitions that delay the next operation.
-   Animated gradients without functional meaning.
-   Movement that makes controls shift under the user's finger or
    pointer.

### Implications

-   Prefer immediate state changes.
-   Keep transitions short and purposeful.
-   Never delay an operation merely to finish an animation.
-   Avoid animation that interferes with input or scrolling.
-   Respect reduced-motion preferences where available.

### Design question

If the animation were removed, would the user lose meaningful
information? If not, it may not be necessary.

------------------------------------------------------------------------

## 9. Consistent component behavior

### Definition

A component should behave consistently wherever it appears, regardless
of the application or screen using it.

This principle is also an architectural objective: shared behavior
belongs in the SDK rather than being independently reimplemented by each
application.

### Examples of component contracts

  Component     Behavior to standardize
  ------------- --------------------------------------------------
  Button        Activation, focus, pressed state, disabled state
  List          Selection, keyboard navigation, scrolling
  Text field    Focus, editing, selection, clipboard
  Dialog        Focus management, confirmation, cancellation
  Menu          Navigation, activation, dismissal
  Scroll pane   Wheel, touch, and keyboard scrolling
  Tab           Selection and keyboard navigation

The table describes areas for standardization, not a claim that every
component must expose identical behavior in every context.

### Implications

A component specification should define:

-   Its purpose and semantics.
-   Its supported input methods.
-   Its states and state transitions.
-   Its activation and dismissal rules.
-   Its focus behavior.
-   Its feedback behavior.
-   Its accessibility considerations.
-   Its visual roles and theme parameters.

Application developers should not have to recreate the behavior of a
button, list, or dialog every time they use one.

### Design questions

-   Do equivalent components behave the same across applications?
-   Are component states defined centrally?
-   Does the SDK provide the interaction behavior, or is it repeatedly
    implemented by application code?
-   Can the visual skin change without changing the component's
    semantics?

------------------------------------------------------------------------

## 10. User control

### Definition

Users should remain informed about and in control of application state
and operations.

This principle reinforces predictability and explicitness. It is
particularly important in development tools, file managers, terminals,
and workspace management.

### Implications

-   Avoid surprising automatic actions.
-   Use appropriate confirmation for destructive operations.
-   Make important state changes visible.
-   Show the current selection and active context.
-   Define save, commit, and cancellation semantics.
-   Provide undo or recovery where practical.
-   Avoid unnecessary modal interruptions.
-   Do not silently discard user work.

### Design questions

-   Does the user know what state the application is in?
-   Can the user understand what will change before committing an
    operation?
-   Can accidental actions be recovered from?
-   Does the application preserve work when an operation fails or is
    canceled?

------------------------------------------------------------------------

## 11. Architectural implications for Squared SDK

The principles suggest a separation of responsibilities. The following
is a proposed direction for organizing the design, not a description of
an already completed SDK architecture.

### Application layer

Examples:

-   sqIDE workspace manager.
-   File browser.
-   Editor.
-   Terminal.
-   Settings and configuration tools.

This layer defines application-specific content, workflows, and
commands.

### Component layer

Examples:

-   Window.
-   Table.
-   Pane.
-   Button.
-   List.
-   Text field.
-   Dialog.
-   Menu.
-   Scroll pane.

This layer provides reusable interface components and their public
semantics.

### Interaction layer

Responsibilities might include:

-   Focus.
-   Selection.
-   Navigation.
-   Input dispatch.
-   Component state.
-   Activation and cancellation.
-   Shared command invocation.

This layer should keep input-device details separate from application
operations.

### Theme and platform layer

Responsibilities might include:

-   Motif-inspired visual skin.
-   Metrics and spacing.
-   Surface and border treatment.
-   Typography.
-   Rendering.
-   Touch-specific hit testing.
-   Keyboard and pointer integration.
-   Platform-specific behavior.

A useful architectural boundary is that applications should not need to
know how a Motif-style button draws its bevel, and a button should not
need to know anything about workspaces.

### Possible relationship

``` text
Application layer
  sqIDE · File Browser · Editor · Terminal
                  |
                  v
Component layer
  Window · Table · Pane · Button · List · Dialog
                  |
                  v
Interaction layer
  Focus · Selection · Navigation · Input · State
                  |
                  v
Theme and platform layer
  Motif skin · Metrics · Rendering · Touch · Keyboard · Pointer
```

The exact boundaries should be reconciled with the existing Squared SDK
architecture before implementation.

------------------------------------------------------------------------

## 12. A practical evaluation framework

The principles become more useful when they can be applied to actual
screens and components.

For each screen or component, review the following:

  -----------------------------------------------------------------------
  Area                                Evaluation question
  ----------------------------------- -----------------------------------
  Visual structure                    Is hierarchy and grouping apparent?

  Explicit controls                   Are important operations
                                      discoverable?

  Predictability                      Are state changes and outcomes
                                      consistent?

  Input independence                  Do applicable input methods work?

  Information density                 Is useful information preserved
                                      without compromising operation?

  Motion                              Does animation communicate
                                      something useful?

  Component consistency               Does the component follow its
                                      shared contract?

  User control                        Can users understand, confirm,
                                      cancel, and recover from
                                      operations?
  -----------------------------------------------------------------------

A review should record:

1.  What already works.
2.  What is incomplete.
3.  What is inconsistent.
4.  What needs to be decided.
5.  What should be tested on a real device.

This is especially important during pre-alpha development. A useful
design review should distinguish an intentional design decision from an
unfinished implementation.

------------------------------------------------------------------------

## 13. Suggested order of investigation

Rather than changing the visual appearance first, investigate the system
in stages.

### Stage 1: Document the existing behavior

-   Inventory the components currently implemented.
-   Record their existing states and input behavior.
-   Identify which behaviors are shared and which are
    application-specific.
-   Preserve working behavior as a baseline.

### Stage 2: Define component contracts

Start with foundational components:

1.  Button.
2.  List and selection.
3.  Text field.
4.  Dialog.
5.  Menu.
6.  Scroll pane.
7.  Focus and navigation.

Define their semantics and supported input methods before expanding the
component library.

### Stage 3: Define the Motif-inspired skin

Investigate:

-   Surface colors.
-   Raised and recessed treatments.
-   Bevel construction.
-   Border thickness.
-   Typography.
-   Spacing and metrics.
-   Selected, focused, pressed, and disabled states.

Keep the visual theme separate from component behavior.

### Stage 4: Validate on mobile hardware

Test:

-   Portrait and landscape.
-   Touch-only operation.
-   Physical keyboard.
-   Pointer input where available.
-   Different display sizes and densities.
-   Scrolling and information density.
-   Reduced-motion behavior.

### Stage 5: Apply the system to sqIDE

Use the workspace manager as an initial real-world evaluation target. It
already exists and exercises useful interface patterns: lists,
selection, metadata, detail presentation, and actions.

The goal is to validate the design system against the actual
application, not replace the application with a mockup.

------------------------------------------------------------------------

## 14. Design principles: concise reference

For use in future design and code reviews:

1.  **Strong visual structure:** Make hierarchy, grouping, and control
    identity apparent through consistent visual organization.
2.  **Explicit controls:** Make important operations discoverable and
    understandable without requiring undocumented gestures.
3.  **Predictable behavior:** Make equivalent operations behave
    consistently and state transitions understandable.
4.  **Input independence:** Support keyboard, pointer, and touch through
    shared application operations wherever those inputs apply.
5.  **Adaptive information density:** Preserve useful information while
    accommodating comfortable interaction across device sizes and input
    methods.
6.  **Purposeful motion:** Use animation only when it communicates
    state, progress, or spatial relationships.
7.  **Consistent component behavior:** Define shared visual and
    interaction contracts in the SDK rather than reimplementing them in
    each application.
8.  **User control:** Keep users informed about state and consequences,
    and provide deliberate confirmation, cancellation, and recovery.

------------------------------------------------------------------------

## 15. Closing direction

The goal is not simply to make Squared applications look like Motif
applications.

The more interesting goal is to build a coherent GUI system that carries
forward the strengths of classic desktop interaction---clarity,
explicitness, consistency, and direct control---while treating mobile
devices and touch as first-class environments.

sqIDE provides a real, working starting point. Its pre-alpha status
makes this a good time to document the intended principles, identify
shared component contracts, and test the direction incrementally.

**The guiding idea: a mobile-first GUI with desktop-grade interaction
discipline, expressed through a restrained Motif-inspired visual
language.**
