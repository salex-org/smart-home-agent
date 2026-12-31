import {Component, Input, TemplateRef} from '@angular/core';
import {NavigationEnd, Router, RouterLink, RouterOutlet} from '@angular/router';
import {MatButtonModule} from '@angular/material/button';
import {MatIconModule} from '@angular/material/icon';
import {MatToolbarModule} from '@angular/material/toolbar';
import {MatMenuModule} from '@angular/material/menu';
import {FormsModule} from '@angular/forms';
import {SettingsComponent} from './settings/settings.component';
import {NgTemplateOutlet} from '@angular/common';
import {MenuComponent} from './menu/menu.component';

@Component({
  selector: 'app-root',
  standalone: true,
  imports: [RouterOutlet, MatButtonModule, MatIconModule, MatToolbarModule, MatMenuModule, RouterLink, FormsModule, NgTemplateOutlet, MenuComponent],
  templateUrl: './app.component.html',
  styleUrl: './app.component.css'
})
export class AppComponent {
  title : string;
  icon : string;

  @Input()
  actions!: TemplateRef<any>;

  constructor(router: Router) {
    this.title = SettingsComponent.pageTitle;
    this.icon = SettingsComponent.icon;
    router.events.subscribe(e => {
      if ( e instanceof  NavigationEnd) {
        let e2 = e as NavigationEnd;

        console.log("View changed to " + router.routerState.snapshot.root.data.toString());
      }
    });
  }

  getTitle() : string {
    return this.title;
  }

  getIcon() : string {
    return this.icon;
  }

  activateView(icon : string, title : string) {
    this.icon = icon;
    this.title = title;
  }

  protected readonly SettingsComponent = SettingsComponent;
}
