import {Component, inject} from '@angular/core';
import {MenuService} from './menu.service';
import {SettingsComponent} from '../settings/settings.component';
import {MatIcon} from '@angular/material/icon';
import {MatIconButton} from '@angular/material/button';
import {MatMenu, MatMenuItem, MatMenuTrigger} from '@angular/material/menu';
import {MatToolbar} from '@angular/material/toolbar';
import {Router, RouterLink, RouterOutlet} from '@angular/router';
import {NgForOf, NgIf} from '@angular/common';
import {MatHint} from '@angular/material/form-field';
import {MatTooltip} from '@angular/material/tooltip';
import {MatDialog} from "@angular/material/dialog";
import {ConfirmationDialog} from "../utils/confirmation.dialog";

@Component({
  selector: 'app-menu',
  standalone: true,
  imports: [
    MatIcon,
    MatIconButton,
    MatMenu,
    MatMenuItem,
    MatToolbar,
    RouterLink,
    RouterOutlet,
    NgForOf,
    MatMenuTrigger,
    NgIf,
    MatHint,
    MatTooltip
  ],
  templateUrl: './menu.component.html',
  styleUrl: './menu.component.css'
})
export class MenuComponent {
  private _confirmDialog = inject(MatDialog);

  constructor(protected menuService : MenuService, private router: Router) {

  }

  back() {
    if(this.menuService.pristineCallback()) {
      this.router.navigate([this.menuService.backRoute]);
    } else {
      const dialogRef = this._confirmDialog.open(ConfirmationDialog, {
        data: {
          title: "Close dialog",
          content: "You will lose unsaved changes"
        },
        disableClose: true
      });
      dialogRef.afterClosed().subscribe(result => {
        if(result === "ok") {
          this.router.navigate([this.menuService.backRoute]);
        }
      });
    }
  }

  protected readonly SettingsComponent = SettingsComponent;
}
