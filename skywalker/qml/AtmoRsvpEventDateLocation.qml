import QtQuick
import skywalker

Column {
    property string userDid
    required property atmorsvpevent atmoRsvpEvent
    readonly property int iconWidth: guiSettings.appFontHeight * 7/8

    spacing: 5

    Row {
        width: parent.width
        spacing: 5
        visible: !isNaN(atmoRsvpEvent.event.startsAt.getTime())

        SkySvg {
            width: iconWidth
            height: width
            svg: SvgOutline.date
        }

        Column {
            width: parent.width - iconWidth - parent.spacing

            // Time of event timezone
            AccessibleText {
                width: parent.width
                font.pointSize: guiSettings.scaledFont(7/8)
                text: `${TimeUtils.formatInZone(atmoRsvpEvent.event.startsAt, atmoRsvpEvent.event.timeZone, "MMM dd, yyyy, hh:mm")}`
                visible: atmoRsvpEvent.event.hasPhysicalLocation()
            }

            // Local time
            AccessibleText {
                width: parent.width
                font.pointSize: guiSettings.scaledFont(7/8)
                text: `${TimeUtils.formatInZone(atmoRsvpEvent.event.startsAt, "", "MMM dd, yyyy, hh:mm")}`
                visible: ((atmoRsvpEvent.event.hasVirtualLocation() && atmoRsvpEvent.event.timeZone && !TimeUtils.isLocalTime(atmoRsvpEvent.event.startsAt, atmoRsvpEvent.event.timeZone)) ||
                          !atmoRsvpEvent.event.hasPhysicalLocation())
            }
        }
    }

    Repeater {
        model: selectLocations()

        Loader {
            required property var modelData

            width: parent.width
            active: {
                switch (modelData.kind) {
                case CommunityEnums.LOCATION_ADDRESS:
                case CommunityEnums.LOCATION_FSQ:
                case CommunityEnums.LOCATION_GEO:
                case CommunityEnums.LOCATION_HTHREE:
                case CommunityEnums.LOCATION_EVENT_URI:
                    return true
                }

                return false
            }

            sourceComponent: {
                switch (modelData.kind) {
                case CommunityEnums.LOCATION_ADDRESS:
                    return addressComp
                case CommunityEnums.LOCATION_FSQ:
                case CommunityEnums.LOCATION_GEO:
                case CommunityEnums.LOCATION_HTHREE:
                    return namedPlaceComp
                case CommunityEnums.LOCATION_EVENT_URI:
                    return eventUriComp
                }

                return null
            }
        }
    }

    Component {
        id: addressComp

        Row {
            readonly property locationaddress address: modelData

            spacing: 5

            SkySvg {
                width: iconWidth
                height: width
                svg: SvgOutline.location
            }

            Column {
                width: parent.width - iconWidth - parent.spacing

                AccessibleText {
                    width: parent.width
                    font.pointSize: guiSettings.scaledFont(7/8)
                    text: address.name
                    visible: address.name
                }

                AccessibleText {
                    width: parent.width
                    font.pointSize: guiSettings.scaledFont(7/8)
                    wrapMode: Text.Wrap
                    text: address.getAddressLine()
                }
            }
        }
    }

    Component {
        id: namedPlaceComp

        Row {
            readonly property var namedPlace: modelData

            spacing: 5

            SkySvg {
                width: iconWidth
                height: width
                svg: SvgOutline.location
            }

            AccessibleText {
                width: parent.width - iconWidth - parent.spacing
                font.pointSize: guiSettings.scaledFont(7/8)
                text: namedPlace.name
            }
        }
    }

    Component {
        id: eventUriComp

        Row {
            readonly property calendareventuri eventUri: modelData

            spacing: 5

            SkySvg {
                width: iconWidth
                height: width
                svg: SvgOutline.link
            }

            AccessibleText {
                width: parent.width - iconWidth - parent.spacing
                font.pointSize: guiSettings.scaledFont(7/8)
                textFormat: Text.RichText
                text: `<a href="${eventUri.uri}" style="color: ${guiSettings.linkColor}; text-decoration: none">${getLinkDisplayText()}</a>`
                onLinkActivated: (link) => root.openLink(link, getLinkDisplayText(), userDid)
            }

            function getLinkDisplayText() {
                if (eventUri.name)
                    return eventUri.name

                return guiSettings.stripHttpFromLink(eventUri.uri)
            }
        }
    }

    function selectLocations() {
        let bestLocation = null
        let selected = []

        for (const location of atmoRsvpEvent.event.locations) {
            if (location.kind === CommunityEnums.LOCATION_ADDRESS) {
                bestLocation = location
                break
            }

            if (location.kind === CommunityEnums.LOCATION_EVENT_URI) {
                selected.push(location)
                continue
            }

            if (!bestLocation && Boolean(location.name))
                bestLocation = location
        }

        if (bestLocation)
            selected.unshift(bestLocation)

        for (const uri of atmoRsvpEvent.event.uris)
            selected.push(uri)

        return selected
    }

    Component.onCompleted: {
        console.debug("MICHEL:", atmoRsvpEvent.event.name, "physical:", atmoRsvpEvent.event.hasPhysicalLocation(), "virtual:", atmoRsvpEvent.event.hasVirtualLocation())
    }
}
