#include "leo_cell_nets.h"

static BOOL CarrierOrder(unsigned action, NSString *number) {
    struct leo_cell_nets_order request = {LEO_NETS_VERSION, action, {0}};
    if (number && ![number getCString:request.number maxLength:sizeof(request.number) encoding:NSASCIIStringEncoding]) return NO;
    return sysctlbyname("kern.leocellnets", NULL, NULL, &request, sizeof request) == 0;
}

@interface HD2CarrierPage : HD2Page {
    struct leo_cell_nets _networks;
    BOOL _visible, _available, _radioReady;
    NSTimeInterval _nextSearch;
}
@end

@implementation HD2CarrierPage
- (void)hd2Read {
    _available = Ask("kern.leocellnets", &_networks, sizeof _networks, LEO_NETS_VERSION);
    struct leo_cell_state cell;
    _radioReady = _available && AskCell(&cell) && cell.radio_allowed && !cell.plane && cell.link != LEO_CELL_LINK_UP;
    NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
    if (_visible && _radioReady && now >= _nextSearch && _networks.state != LEO_NETS_SEARCHING && _networks.pick != LEO_PICK_TRYING) {
        BOOL accepted = CarrierOrder(LEO_NETS_SCAN, nil);
        _nextSearch = now + (accepted ? 45 : 10);
        if (accepted) _networks.state = LEO_NETS_SEARCHING;
    }
}
- (void)hd2Fill:(NSMutableArray *)rows {
    NSString *note = nil;
    if (!_available) note = @"CARRIER_UNAVAILABLE";
    else if (!_radioReady) note = @"CARRIER_WAIT";
    else if (_networks.pick == LEO_PICK_TRYING) note = @"CARRIER_PICKING";
    else if (_networks.pick == LEO_PICK_REFUSED) note = @"CARRIER_REFUSED";
    else if (_networks.state == LEO_NETS_SEARCHING) note = @"CARRIER_SCAN";
    else if (_networks.state == LEO_NETS_FAILED) note = @"CARRIER_FAILED";
    else if (_networks.pick == LEO_PICK_OK) note = @"CARRIER_SELECTED";
    else if (!_networks.count) note = @"CARRIER_EMPTY";
    [rows addObject:[self hd2Group:nil footer:note ? [self hd2Text:note] : nil]];
    BOOL ready = _radioReady && _networks.pick != LEO_PICK_TRYING;
    [rows addObject:[self hd2Button:@"CARRIER_AUTO" action:@selector(selectCarrier:) enabled:ready]];
    for (unsigned i = 0; _available && i < _networks.count && i < LEO_NETS_MAX; ++i) {
        struct leo_net e = _networks.net[i];
        e.name[sizeof e.name - 1] = e.number[sizeof e.number - 1] = 0;
        NSString *number = [NSString stringWithUTF8String:e.number];
        if (![number length]) continue;
        NSString *name = [NSString stringWithUTF8String:e.name];
        NSString *title = [name length] && ![name isEqualToString:number] ? [NSString stringWithFormat:@"%@ (%@)",name,number] : number;
        PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:title target:self set:NULL get:NULL detail:Nil cell:[PSTableCell cellTypeFromString:@"PSButtonCell"] edit:Nil];
        [row setProperty:number forKey:@"carrierNumber"];
        [row setProperty:[NSNumber numberWithBool:ready] forKey:ENABLED];
        [row setButtonAction:@selector(selectCarrier:)];
        [rows addObject:row];
    }
}
- (void)selectCarrier:(PSSpecifier *)row {
    NSString *number = [row propertyForKey:@"carrierNumber"];
    CarrierOrder(number ? LEO_NETS_PICK : LEO_NETS_AUTO, number);
    [self hd2Look:nil];
}
- (void)viewWillAppear:(BOOL)animated {
    _visible = YES;
    _nextSearch = 0;
    [super viewWillAppear:animated];
    [self setTitle:[self hd2Text:@"CARRIERS"]];
}
- (void)viewWillDisappear:(BOOL)animated {
    _visible = NO;
    [super viewWillDisappear:animated];
    if (_available) CarrierOrder(LEO_NETS_FORGET, nil);
}
@end
